// Parachutes, drawn as shaded triangles in screen pixels with the same tool as the rain. No game code in here: the preview draws the same ones.
// A squad comes down as five soldiers under round canopies, a vehicle on its platform under a cluster of five. Bodies are made of tapered blocks, sorted by distance; far away only the big ones are drawn. Picture only: where a unit lands is worked out in drop.h.
#pragma once
struct ChuteRow { float from[3], to[3], hx, hy; int step, dive; unsigned char big, seed; }; // big: 0 a squad, 1 a tracked vehicle, 2 a crate, 3 a truck or jeep, 4 an armoured car or carrier on wheels
// the door of the plane, the place on the ground, the way of the plane, the step of the jump, the steps of free fall before the canopy opens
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
// One block between two ends: at each end a middle (metres: along the way, to the left, up) and half the size along the way and across. Turned by the way of the plane.
struct ChutePart { float a[3], wa[2], b[3], wb[2]; const float* rgb; unsigned char detail; }; // detail: 0 always drawn, 1 only near
static float ChuteSize(const ChutePen& c, const float* at) { float s[3]; if (!ChuteAt(c, at, s)) return 0; const LampView& v = *c.v; return CHUTE_METRE * v.height / 2 * RainRoot(v.up[0] * v.up[0] + v.up[1] * v.up[1] + v.up[2] * v.up[2]) / s[2]; } // pixels of a metre
static void ChuteParts(ChutePen& c, const float* at, float hx, float hy, const ChutePart* part, int parts, float alpha) {
    const float size = ChuteSize(c, at); if (size < 0.4f) return; const bool near_ = size > 7; int order[40], n = 0; float away[40]; const LampView& v = *c.v; const float f = v.away[0] * hx + v.away[1] * hy, l = v.away[1] * hx - v.away[0] * hy;
    for (int i = 0; i < parts && n < 40; ++i) { const ChutePart& p = part[i]; if (p.detail && !near_) continue; away[i] = f * (p.a[0] + p.b[0]) + l * (p.a[1] + p.b[1]) + v.away[2] * (p.a[2] + p.b[2]); int k = n++; auto over = [&](int x, int y) { return part[x].a[2] < part[x].b[2] + 0.001f && part[y].a[2] < part[y].b[2] + 0.001f && part[x].a[2] - (part[x].a[2] == part[x].b[2] ? part[x].wa[1] : 0) >= part[y].b[2] - 0.03f; }; /* what stands on another block is drawn after it: the camera looks down */ while (k && (over(order[k - 1], i) || (!over(i, order[k - 1]) && away[order[k - 1]] < away[i]))) { order[k] = order[k - 1]; --k; } order[k] = i; } // the farthest first
    static const float SUN[3] = {0.45f, 0.35f, 0.82f}; static const int F[6][4] = {{0, 1, 2, 3}, {7, 6, 5, 4}, {0, 4, 5, 1}, {1, 5, 6, 2}, {2, 6, 7, 3}, {3, 7, 4, 0}};
    for (int o = 0; o < n; ++o) { const ChutePart& p = part[order[o]]; float w[8][3], s[8][3]; bool seen = true; const float dx = p.b[0] - p.a[0], dz = p.b[2] - p.a[2], len = RainRoot(dx * dx + dz * dz); const bool rod = len > 0.001f && dx * dx > dz * dz; /* a barrel: its ends stand square to its way; all else keeps level ends */ const float ux = rod ? dz / len : 1, uz = rod ? -dx / len : 0, dy = p.b[1] - p.a[1]; const bool lying = len < 0.001f && (dy > 0.001f || dy < -0.001f);
        if (lying) { // a wheel: eight corners
            float q[2][8][3]; for (int e = 0; e < 2 && seen; ++e) for (int i = 0; i < 8 && seen; ++i) { static const float R[8][2] = {{1, 0}, {0.707f, 0.707f}, {0, 1}, {-0.707f, 0.707f}, {-1, 0}, {-0.707f, -0.707f}, {0, -1}, {0.707f, -0.707f}}; const float* m = e ? p.b : p.a; const float x = m[0] + R[i][0] * p.wa[0] * 1.06f, y = m[1], z = m[2] + R[i][1] * p.wa[1] * 1.06f, g[3] = {at[0] + (hx * x - hy * y) * CHUTE_METRE, at[1] + (hy * x + hx * y) * CHUTE_METRE, at[2] + z * CHUTE_METRE}; seen = ChuteAt(c, g, q[e][i]); } if (!seen) continue;
            for (int i = 0; i < 8; ++i) { const int k = (i + 1) & 7; const float r[4][3] = {{q[0][i][0], q[0][i][1]}, {q[1][i][0], q[1][i][1]}, {q[1][k][0], q[1][k][1]}, {q[0][k][0], q[0][k][1]}}; ChuteFace(c, r, 4, p.rgb, i < 4 ? 0.85f : 0.5f, alpha, 1); }
            ChuteFace(c, q[0], 8, p.rgb, 0.62f, alpha, 1); { float r[8][3]; for (int i = 0; i < 8; ++i) for (int j = 0; j < 3; ++j) r[i][j] = q[1][7 - i][j]; ChuteFace(c, r, 8, p.rgb, 0.72f, alpha, 1); } continue;
        }
        for (int i = 0; i < 8 && seen; ++i) { const float* m = i < 4 ? p.a : p.b; const float* h = i < 4 ? p.wa : p.wb; const int q = i & 3; const float e = (q == 0 || q == 3 ? 1 : -1) * h[0], g = (q < 2 ? 1 : -1) * h[1]; const float x = m[0] + (lying ? e : e * ux), y = m[1] + (lying ? 0 : g), z = m[2] + (lying ? g : e * uz);
            w[i][0] = at[0] + (hx * x - hy * y) * CHUTE_METRE; w[i][1] = at[1] + (hy * x + hx * y) * CHUTE_METRE; w[i][2] = at[2] + z * CHUTE_METRE; seen = ChuteAt(c, w[i], s[i]); } if (!seen) continue;
        float mid[3] = {}; for (auto& q : w) for (int i = 0; i < 3; ++i) mid[i] += q[i] * 0.125f;
        for (auto& q : F) { float a[3], b[3], r[4][3], n_[3], d = 0; for (int i = 0; i < 3; ++i) { a[i] = w[q[2]][i] - w[q[0]][i]; b[i] = w[q[3]][i] - w[q[1]][i]; } n_[0] = a[1] * b[2] - a[2] * b[1]; n_[1] = a[2] * b[0] - a[0] * b[2]; n_[2] = a[0] * b[1] - a[1] * b[0]; for (int i = 0; i < 3; ++i) d += n_[i] * ((w[q[0]][i] + w[q[2]][i]) * 0.5f - mid[i]); const float k = RainRoot(n_[0] * n_[0] + n_[1] * n_[1] + n_[2] * n_[2]); if (k < 1) continue; const float turn = d < 0 ? -1.0f / k : 1.0f / k;
            for (float& q_ : n_) q_ *= turn;
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) r[i][j] = s[q[i]][j]; const float area = (r[2][0] - r[0][0]) * (r[3][1] - r[1][1]) - (r[2][1] - r[0][1]) * (r[3][0] - r[1][0]); if ((area < 0) != (turn > 0)) continue; /* its back */
            float lit = n_[0] * SUN[0] + n_[1] * SUN[1] + n_[2] * SUN[2]; if (lit < 0) lit = 0; ChuteFace(c, r, 4, p.rgb, 0.56f + 0.2f * (n_[2] > 0 ? n_[2] : 0) + 0.46f * lit, alpha, 0); }
    }
}
static const float CP_CLOTH[3] = {104, 108, 74}, CP_DARK[3] = {58, 60, 46}, CP_SKIN[3] = {178, 142, 112}, CP_PACK[3] = {82, 80, 58}, CP_IRON[3] = {46, 48, 48}, CP_PAINT[3] = {106, 114, 78}, CP_PAINT2[3] = {88, 96, 66}, CP_RUBBER[3] = {44, 43, 40}, CP_WOOD[3] = {134, 112, 76}, CP_GLASS[3] = {70, 86, 96}, CP_TARP[3] = {126, 124, 92};
static void ChuteSoldier(ChutePen& c, const float* load, float hx, float hy, float swing, float down, float alpha) { // hangs in the harness: arms up at the lines, knees bent a little, the bag on a line below him until he lands
    const float s = swing * 0.12f, k = down ? 0.02f : 0.16f; const ChutePart P[] = {
        {{0.03f + k, 0.13f, 0.44f}, {0.07f, 0.07f}, {0.02f, 0.11f, 0.88f}, {0.1f, 0.095f}, CP_CLOTH, 0}, {{0.03f + k, -0.13f, 0.44f}, {0.07f, 0.07f}, {0.02f, -0.11f, 0.88f}, {0.1f, 0.095f}, CP_CLOTH, 0}, // thighs
        {{0.0f - s, 0.13f, 0.1f}, {0.055f, 0.055f}, {0.03f + k, 0.13f, 0.46f}, {0.068f, 0.068f}, CP_CLOTH, 0}, {{0.0f + s, -0.13f, 0.1f}, {0.055f, 0.055f}, {0.03f + k, -0.13f, 0.46f}, {0.068f, 0.068f}, CP_CLOTH, 0},
        {{0.05f - s, 0.13f, 0.0f}, {0.14f, 0.055f}, {0.03f - s, 0.13f, 0.12f}, {0.08f, 0.055f}, CP_DARK, 1}, {{0.05f + s, -0.13f, 0.0f}, {0.14f, 0.055f}, {0.03f + s, -0.13f, 0.12f}, {0.08f, 0.055f}, CP_DARK, 1}, // boots
        {{0.0f, 0, 0.84f}, {0.115f, 0.175f}, {0.0f, 0, 1.0f}, {0.115f, 0.165f}, CP_DARK, 1}, {{0.0f, 0, 0.98f}, {0.115f, 0.165f}, {0.0f, 0, 1.42f}, {0.13f, 0.225f}, CP_CLOTH, 0}, // belt, chest
        {{-0.2f, 0, 0.98f}, {0.09f, 0.15f}, {-0.2f, 0, 1.4f}, {0.1f, 0.17f}, CP_PACK, 0}, {{0.17f, 0, 0.9f}, {0.07f, 0.14f}, {0.17f, 0, 1.1f}, {0.07f, 0.14f}, CP_PACK, 1}, // main and reserve
        {{0.02f, 0.27f, 1.38f}, {0.065f, 0.065f}, {0.1f, 0.36f, 1.62f}, {0.055f, 0.055f}, CP_CLOTH, 0}, {{0.02f, -0.27f, 1.38f}, {0.065f, 0.065f}, {0.1f, -0.36f, 1.62f}, {0.055f, 0.055f}, CP_CLOTH, 0}, // upper arms
        {{0.1f, 0.36f, 1.6f}, {0.052f, 0.052f}, {0.0f, 0.22f, 1.88f}, {0.042f, 0.042f}, CP_CLOTH, 0}, {{0.1f, -0.36f, 1.6f}, {0.052f, 0.052f}, {0.0f, -0.22f, 1.88f}, {0.042f, 0.042f}, CP_CLOTH, 0},
        {{0.0f, 0.22f, 1.87f}, {0.045f, 0.04f}, {0.0f, 0.2f, 1.96f}, {0.04f, 0.035f}, CP_SKIN, 1}, {{0.0f, -0.22f, 1.87f}, {0.045f, 0.04f}, {0.0f, -0.2f, 1.96f}, {0.04f, 0.035f}, CP_SKIN, 1},
        {{0.02f, 0, 1.42f}, {0.06f, 0.06f}, {0.03f, 0, 1.5f}, {0.06f, 0.06f}, CP_SKIN, 1}, {{0.035f, 0, 1.48f}, {0.095f, 0.078f}, {0.03f, 0, 1.64f}, {0.105f, 0.085f}, CP_SKIN, 0}, // neck, face
        {{0.02f, 0, 1.6f}, {0.15f, 0.125f}, {0.01f, 0, 1.68f}, {0.135f, 0.115f}, CP_DARK, 0}, {{0.01f, 0, 1.675f}, {0.135f, 0.115f}, {0.0f, 0, 1.75f}, {0.07f, 0.06f}, CP_DARK, 0}, // helmet
        {{-0.05f, 0.3f, 0.62f}, {0.035f, 0.022f}, {0.05f, 0.27f, 1.36f}, {0.05f, 0.022f}, CP_IRON, 1}, // rifle at his side
    }; ChuteParts(c, load, hx, hy, P, sizeof P / sizeof *P, alpha);
}
static void ChuteVehicle(ChutePen& c, const float* load, float hx, float hy, int what, float alpha) {
    static const ChutePart BASE[] = {{{0, 0, 0}, {2.75f, 1.4f}, {0, 0, 0.16f}, {2.75f, 1.4f}, CP_WOOD, 0}};
#define WHEEL(x, y, r) {{x, y - 0.13f, 0.16f + r}, {r * 0.92f, r * 0.92f}, {x, y + 0.13f, 0.16f + r}, {r * 0.92f, r * 0.92f}, CP_RUBBER, 0}, {{x, y < 0 ? y - 0.16f : y + 0.1f, 0.16f + r}, {r * 0.45f, r * 0.45f}, {x, y < 0 ? y - 0.1f : y + 0.16f, 0.16f + r}, {r * 0.45f, r * 0.45f}, CP_PAINT2, 1}
    static const ChutePart TRACKED[] = {
        {{0, 1.12f, 0.16f}, {1.95f, 0.19f}, {0, 1.12f, 0.46f}, {2.45f, 0.19f}, CP_RUBBER, 0}, {{0, -1.12f, 0.16f}, {1.95f, 0.19f}, {0, -1.12f, 0.46f}, {2.45f, 0.19f}, CP_RUBBER, 0}, {{0, 1.12f, 0.46f}, {2.45f, 0.19f}, {0, 1.12f, 0.8f}, {2.3f, 0.19f}, CP_RUBBER, 0}, {{0, -1.12f, 0.46f}, {2.45f, 0.19f}, {0, -1.12f, 0.8f}, {2.3f, 0.19f}, CP_RUBBER, 0},
        {{-1.5f, 1.32f, 0.42f}, {0.2f, 0.2f}, {-1.5f, 1.36f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{-0.75f, 1.32f, 0.42f}, {0.2f, 0.2f}, {-0.75f, 1.36f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{0, 1.32f, 0.42f}, {0.2f, 0.2f}, {0, 1.36f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{0.75f, 1.32f, 0.42f}, {0.2f, 0.2f}, {0.75f, 1.36f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{1.5f, 1.32f, 0.42f}, {0.2f, 0.2f}, {1.5f, 1.36f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1},
        {{-1.5f, -1.36f, 0.42f}, {0.2f, 0.2f}, {-1.5f, -1.32f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{-0.75f, -1.36f, 0.42f}, {0.2f, 0.2f}, {-0.75f, -1.32f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{0, -1.36f, 0.42f}, {0.2f, 0.2f}, {0, -1.32f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{0.75f, -1.36f, 0.42f}, {0.2f, 0.2f}, {0.75f, -1.32f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1}, {{1.5f, -1.36f, 0.42f}, {0.2f, 0.2f}, {1.5f, -1.32f, 0.42f}, {0.2f, 0.2f}, CP_PAINT2, 1},
        {{0.05f, 0, 0.8f}, {2.55f, 1.32f}, {-0.35f, 0, 1.28f}, {1.95f, 1.12f}, CP_PAINT, 0}, {{0.25f, 0, 1.28f}, {0.78f, 0.74f}, {0.15f, 0, 1.68f}, {0.48f, 0.5f}, CP_PAINT2, 0}, {{0.8f, 0, 1.5f}, {0.05f, 0.05f}, {2.35f, 0, 1.56f}, {0.035f, 0.035f}, CP_IRON, 0}, {{0.05f, 0.22f, 1.68f}, {0.18f, 0.18f}, {0.05f, 0.22f, 1.75f}, {0.17f, 0.17f}, CP_PAINT, 1}, {{-1.5f, 0, 1.28f}, {0.5f, 0.75f}, {-1.5f, 0, 1.33f}, {0.48f, 0.72f}, CP_DARK, 1}};
    static const ChutePart TRUCK[] = {WHEEL(1.55f, 0.95f, 0.42f), WHEEL(1.55f, -0.95f, 0.42f), WHEEL(-1.45f, 0.95f, 0.42f), WHEEL(-1.45f, -0.95f, 0.42f), {{0, 0, 0.55f}, {2.35f, 0.62f}, {0, 0, 0.8f}, {2.35f, 0.62f}, CP_DARK, 0},
        {{1.95f, 0, 0.75f}, {0.5f, 0.88f}, {1.9f, 0, 1.25f}, {0.45f, 0.84f}, CP_PAINT, 0}, {{1.0f, 0, 0.8f}, {0.5f, 0.98f}, {0.95f, 0, 1.4f}, {0.5f, 0.96f}, CP_PAINT, 0}, {{0.98f, 0, 1.4f}, {0.5f, 0.95f}, {0.88f, 0, 1.95f}, {0.4f, 0.86f}, CP_GLASS, 0}, {{0.88f, 0, 1.95f}, {0.42f, 0.88f}, {0.88f, 0, 2.0f}, {0.4f, 0.84f}, CP_PAINT, 0},
        {{-0.95f, 0, 0.85f}, {1.4f, 1.05f}, {-0.95f, 0, 1.3f}, {1.4f, 1.05f}, CP_PAINT2, 0}, {{-0.95f, 0, 1.3f}, {1.38f, 1.03f}, {-0.95f, 0, 2.0f}, {1.36f, 0.96f}, CP_TARP, 0}, {{-0.95f, 0, 2.0f}, {1.36f, 0.96f}, {-0.95f, 0, 2.2f}, {1.34f, 0.55f}, CP_TARP, 0}};
    static const ChutePart CAR[] = {WHEEL(1.75f, 1.05f, 0.45f), WHEEL(1.75f, -1.05f, 0.45f), WHEEL(0.6f, 1.05f, 0.45f), WHEEL(0.6f, -1.05f, 0.45f), WHEEL(-0.6f, 1.05f, 0.45f), WHEEL(-0.6f, -1.05f, 0.45f), WHEEL(-1.75f, 1.05f, 0.45f), WHEEL(-1.75f, -1.05f, 0.45f),
        {{0.1f, 0, 0.55f}, {2.2f, 0.88f}, {0, 0, 1.05f}, {2.7f, 1.22f}, CP_PAINT, 0}, {{0, 0, 1.05f}, {2.7f, 1.22f}, {-0.3f, 0, 1.68f}, {2.05f, 0.85f}, CP_PAINT, 0}, {{0.45f, 0, 1.68f}, {0.52f, 0.52f}, {0.42f, 0, 2.0f}, {0.34f, 0.36f}, CP_PAINT2, 0}, {{0.8f, 0, 1.84f}, {0.045f, 0.045f}, {1.95f, 0, 1.9f}, {0.03f, 0.03f}, CP_IRON, 0}, {{-1.4f, 0, 1.68f}, {0.6f, 0.6f}, {-1.4f, 0, 1.73f}, {0.58f, 0.56f}, CP_DARK, 1}};
#undef WHEEL
    ChuteParts(c, load, hx, hy, BASE, 1, alpha); if (what == 3) ChuteParts(c, load, hx, hy, TRUCK, sizeof TRUCK / sizeof *TRUCK, alpha); else if (what == 4) ChuteParts(c, load, hx, hy, CAR, sizeof CAR / sizeof *CAR, alpha); else ChuteParts(c, load, hx, hy, TRACKED, sizeof TRACKED / sizeof *TRACKED, alpha);
}
static float ChuteWave(float x) { x -= (int)x; return RainWave(x); }
static void ChuteOne(ChutePen& c, const ChuteRow& r, float steps) { // steps since the jump, with parts
    const int big = r.big & 7; // 8: the unit itself hangs there, only its parachutes are drawn
    const float all = steps * 0.2f; steps -= r.dive; const bool free_ = steps < 0; if (all < 0) return; const float t = free_ ? 0 : steps / CHUTE_FALL; if (t > 1.09f) return; const float sec = free_ ? 0 : steps * 0.2f, down = t < 1 ? t : 1, high = r.from[2], opens = r.dive ? r.to[2] + 15000 : high, M = CHUTE_METRE; static const float WHITE[3] = {226, 222, 204}, GREEN[3] = {150, 152, 112}, DARK[3] = {74, 74, 64};
    float open = (sec - 0.9f) / 1.3f; if (open < 0) open = 0; if (open > 1) open = 1; open = open * open * (3 - 2 * open); const float gone = t > 1 ? (t - 1) / 0.09f : 0, alpha = gone > 0.3f ? (1 - gone) / 0.7f : 1; float early = all / 2.2f; if (early > 1) early = 1; const float slide = early * (2 - early); // thrown forward first, then straight down
    const int men = big ? 1 : 5; const bool crate = big == 2; for (int i = 0; i < men; ++i) {
        const float odd = ((r.seed * 37 + i * 91) % 64) / 64.0f, sway = ChuteWave(all * 0.21f + odd) * (1 - gone), sway2 = ChuteWave(all * 0.17f + odd * 3); float late = men > 1 ? i * 0.35f : 0; if (all - late < 0) continue;
        const float a = (odd + i) * 1.2566f, ring = men > 1 ? (i ? 11.0f : 0) * M * slide : 0, ox = CHUTE_RING[(i * 5 + r.seed) % 12][0] * ring, oy = CHUTE_RING[(i * 5 + r.seed) % 12][1] * ring; (void)a;
        const float ground = r.to[2], z = free_ ? high - (high - opens) * all / (r.dive * 0.2f) : opens - (opens - ground) * down; const float load[3] = {r.from[0] + (r.to[0] - r.from[0]) * slide + ox + sway * 0.7f * M, r.from[1] + (r.to[1] - r.from[1]) * slide + oy + sway2 * 0.7f * M, (z < ground ? ground : z) + (men > 1 ? (odd * 9 * (1 - down)) * M : 0)};
        const float sink = 1 - gone; // on the ground the canopy falls together
        if (crate) {
            static const float WOOD[3] = {150, 122, 78}, TARP[3] = {96, 104, 66}; const float hang[3] = {load[0], load[1], load[2] + 2.9f * M}, m[3] = {hang[0] + sway * 1.2f * M, hang[1] + sway2 * 1.2f * M, hang[2] + 9.5f * M * sink * (0.6f + 0.4f * open) + 0.4f * M};
            static const ChutePart BOX[] = {{{0, 0, 0}, {1.3f, 1.1f}, {0, 0, 0.2f}, {1.3f, 1.1f}, CP_DARK, 0}, {{0, 0, 0.2f}, {1.2f, 1.0f}, {0, 0, 1.2f}, {1.2f, 1.0f}, WOOD, 0}, {{0, 0, 1.2f}, {1.24f, 1.04f}, {0, 0, 1.6f}, {1.1f, 0.85f}, TARP, 0}}; ChuteParts(c, load, r.hx, r.hy, BOX, 3, alpha);
            for (int e = 0; e < 4; ++e) { const float x = e & 1 ? 1.1f : -1.1f, y = e & 2 ? 0.9f : -0.9f, p[3] = {load[0] + (r.hx * x - r.hy * y) * M, load[1] + (r.hy * x + r.hx * y) * M, load[2] + 1.5f * M}; ChuteLine(c, p, hang, 0.06f, DARK, 0.8f * alpha); }
            ChuteDome(c, m, hang, (0.9f + 5.6f * open) * M, r.seed & 1 ? GREEN : WHITE, alpha, odd, *c.v);
        } else if (big) {
            static const float P[5][2] = {{0, 0}, {1, 0.1f}, {-0.2f, 1}, {-1, -0.1f}, {0.2f, -1}}; const float hang[3] = {load[0], load[1], load[2] + 3.6f * M}; const float radius = (1.2f + 5.0f * open) * M;
            if (!(r.big & 8)) ChuteVehicle(c, load, r.hx, r.hy, big, alpha);
            for (int e = 0; e < 4; ++e) { const float x = e & 1 ? 2.3f : -2.5f, y = e & 2 ? 1.2f : -1.2f, p[3] = {load[0] + (r.hx * x - r.hy * y) * M, load[1] + (r.hy * x + r.hx * y) * M, load[2] + 1.35f * M}; ChuteLine(c, p, hang, 0.08f, DARK, 0.8f * alpha); }
            int order[5] = {0, 1, 2, 3, 4}; const LampView& v = *c.v; auto far_ = [&](int k) { return v.away[0] * P[k][0] + v.away[1] * P[k][1]; }; for (int k = 1; k < 5; ++k) for (int j = k; j && far_(order[j]) > far_(order[j - 1]); --j) { const int q = order[j]; order[j] = order[j - 1]; order[j - 1] = q; }
            for (int k : order) { const float w = 7.6f * M * (0.25f + 0.75f * open), m[3] = {hang[0] + P[k][0] * w + sway * 1.2f * M, hang[1] + P[k][1] * w + sway2 * 1.2f * M, hang[2] + (k ? 13.0f : 14.5f) * M * sink * (0.6f + 0.4f * open) + 0.6f * M}; ChuteDome(c, m, hang, radius, WHITE, alpha, odd, v); }
        } else {
            const float neck[3] = {load[0], load[1], load[2] + 1.92f * M}; { const float fx = ChuteWave(odd), fy = ChuteWave(odd + 0.25f), fl = RainRoot(fx * fx + fy * fy); ChuteSoldier(c, load, fl > 0.01f ? fx / fl : 1, fl > 0.01f ? fy / fl : 0, ChuteWave(all * 0.4f + odd) * (1 - gone), t >= 1, alpha); }
            const float m[3] = {load[0] + sway * 1.1f * M, load[1] + sway2 * 1.1f * M, load[2] + (2.2f + 6.2f * sink * (0.5f + 0.5f * open)) * M}; ChuteDome(c, m, neck, (0.5f + 4.1f * open) * M, r.seed & 1 ? GREEN : WHITE, alpha, odd, *c.v);
        }
    }
}
static int ChuteBuild(const ChuteRow* row, int rows, const LampView& v, float now, float light, RainPoint* p, unsigned* n, int& numbers) { // now: step of the battle, with parts. Returns the points
    ChutePen c = {p, n, 0, 0, &v, light}; int order[CHUTES]; float d[CHUTES]; int k = 0; for (int i = 0; i < rows && k < CHUTES; ++i) { const float a = now - row[i].step; if (a < 0 || a > row[i].dive + CHUTE_FALL * 1.09f) continue; d[i] = v.away[0] * row[i].to[0] + v.away[1] * row[i].to[1] + v.away[2] * row[i].to[2] + v.away[3]; order[k++] = i; }
    for (int i = 1; i < k; ++i) for (int j = i; j && d[order[j]] > d[order[j - 1]]; --j) { const int q = order[j]; order[j] = order[j - 1]; order[j - 1] = q; } for (int i = 0; i < k; ++i) ChuteOne(c, row[order[i]], now - row[order[i]].step); numbers = c.numbers; return c.points;
}
