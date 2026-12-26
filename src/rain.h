// The drops of the rain, as plain triangles in screen pixels. No game code in here: the preview tool draws the same drops.
// The rain hangs around the camera, in three depths. It turns with the view, slants with the wind and is blurred along its way during one
// picture, as on film. A drop is a soft streak: full in the middle, clear at both sides and both ends.
#pragma once
struct RainPoint { float x, y, z; unsigned char blue, green, red, alpha; float u, v; /* u: 0.5 solid, 1 clear (the soft edge of the tool), v: 0.5 */ }; static_assert(sizeof(RainPoint) == 24, "vertex of the game's painter");
struct RainView { float right[3], up[3], ahead[3]; float width, height; }; // right and up: scaled, so that right * way / (ahead * way) is -1..1 at the edges
struct RainSky { float time, power, gust[3], light; }; // seconds, 0..1, the wind in metres per second (x, y) and unused, 0..1
struct RainDepth { float box; int drops; float wide, alpha; }; // metres, count, metres, 0..1
static const RainDepth RAIN[3] = {{5, 700, 0.0036f, 0.36f}, {13, 4200, 0.0058f, 0.46f}, {34, 7600, 0.0115f, 0.40f}}; static const int RAIN_MOST = 700 + 4200 + 7600;
static float RainRoot(float x) { if (!(x > 0)) return 0; union { float f; unsigned i; } u = {x}; u.i = 0x5f375a86u - (u.i >> 1); u.f *= 1.5f - 0.5f * x * u.f * u.f; u.f *= 1.5f - 0.5f * x * u.f * u.f; return x * u.f; }
static float RainPart(float x) { int i = (int)x; if (x < 0) --i; return x - i; } // the part behind the point
static float RainWave(float x) { x = RainPart(x); x = x < 0.5f ? x * 4 - 1 : 3 - x * 4; return x * (1.5f - 0.5f * x * x); } // -1..1, soft
static const int RAIN_SHOWN = 6000;
static int RainBuild(const RainView& v, const RainSky& s, float share, RainPoint* out, unsigned* index) { // 5 points and 12 numbers per drop; returns the drops
    static float dice[RAIN_MOST][6]; static bool ready; if (!ready) { ready = true; unsigned seed = 7919; for (auto& t : dice) for (float& q : t) { seed = seed * 1664525u + 1013904223u; q = (seed >> 8) * (1 / 16777216.0f); } }
    int n = 0, first = 0; const float shutter = 0.027f;
    for (int d = 0; d < 3; ++d) {
        const RainDepth& D = RAIN[d]; const float box = D.box, half = box / 2;
        for (int i = 0; i < D.drops * share; ++i) {
            const float* r = dice[first + i]; if (r[5] * 0.96f > s.power * 1.2f) continue;
            const float fall = 8.2f + 2.2f * r[3], way[3] = {s.gust[0] + (r[4] - 0.5f) * 0.7f, s.gust[1] + (r[5] - 0.5f) * 0.7f, -fall}; // big drops are faster
            float p[3]; for (int k = 0; k < 3; ++k) p[k] = (RainPart(r[k] + way[k] * s.time / box) - 0.5f) * box + v.ahead[k] * half * 0.92f; // the box lies in front of the eye
            // sheets of heavier rain walk through the picture
            const float sheet = 0.5f + 0.27f * RainWave((p[0] * 0.8f + p[1] * 0.6f) / (box * 1.3f) - s.time * 0.31f + d * 0.37f) + 0.23f * RainWave((p[0] * -0.5f + p[1] * 0.9f) / (box * 0.7f) + s.time * 0.17f); if (r[5] * 0.96f > s.power * (0.45f + 0.75f * sheet)) continue;
            const float e[3] = {p[0] + way[0] * shutter * (0.8f + r[4]), p[1] + way[1] * shutter * (0.8f + r[4]), p[2] + way[2] * shutter * (0.8f + r[4])};
            const float za = p[0] * v.ahead[0] + p[1] * v.ahead[1] + p[2] * v.ahead[2], zb = e[0] * v.ahead[0] + e[1] * v.ahead[1] + e[2] * v.ahead[2]; if (za < 0.35f || zb < 0.35f) continue;
            const float hw = v.width / 2, hh = v.height / 2, ax = hw + hw * (p[0] * v.right[0] + p[1] * v.right[1] + p[2] * v.right[2]) / za, ay = hh - hh * (p[0] * v.up[0] + p[1] * v.up[1] + p[2] * v.up[2]) / za,
                bx = hw + hw * (e[0] * v.right[0] + e[1] * v.right[1] + e[2] * v.right[2]) / zb, by = hh - hh * (e[0] * v.up[0] + e[1] * v.up[1] + e[2] * v.up[2]) / zb;
            if ((ax < 0 && bx < 0) || (ax > v.width && bx > v.width) || (ay < 0 && by < 0) || (ay > v.height && by > v.height)) continue;
            float dx = bx - ax, dy = by - ay, len = RainRoot(dx * dx + dy * dy); if (len < 0.01f) { dy = len = 0.01f; dx = 0; } dx /= len; dy /= len; if (len > v.height * 0.6f) continue;
            const float z = (za + zb) / 2, focal = hh / RainRoot(v.up[0] * v.up[0] + v.up[1] * v.up[1] + v.up[2] * v.up[2] > 0 ? 1 / (v.up[0] * v.up[0] + v.up[1] * v.up[1] + v.up[2] * v.up[2]) : 1); // pixels per metre at one metre
            float wide = D.wide * (0.75f + 0.5f * r[3]) * focal / z, a = D.alpha * (0.7f + 0.6f * r[4]); const float blur = z < 2.2f ? (2.2f - z) * v.height * 0.0016f : 0; // drops right in front of the lens are out of focus
            if (blur > 0) { a *= wide / (wide + blur); wide += blur; } const float least = v.height * 0.0011f; if (wide < least) { a *= wide / least; wide = least; } // thinner than a pixel: fainter instead
            const float far_ = z / (half * 1.85f), near_ = (z - 0.35f) / 0.5f; if (far_ > 0.7f) a *= far_ > 1 ? 0 : (1 - far_) / 0.3f; if (near_ < 1) a *= near_; // no drop appears or goes at once
            const float more = len < wide * 3 ? (wide * 3 - len) / 2 : 0; const float x0 = ax - dx * more, y0 = ay - dy * more, x1 = bx + dx * more, y1 = by + dy * more, mx = x0 + (x1 - x0) * 0.6f, my = y0 + (y1 - y0) * 0.6f; // the head is brighter than the tail
            const unsigned char al = (unsigned char)(a * 255 > 200 ? 200 : a * 255 + 0.5f), R = (unsigned char)(196 * s.light), G = (unsigned char)(207 * s.light), B = (unsigned char)(219 * s.light); if (al < 3) continue;
            RainPoint* o = out + n * 5; const float px[5] = {x0, mx - dy * wide, mx + dy * wide, x1, mx}, py[5] = {y0, my + dx * wide, my - dx * wide, y1, my}; for (int k = 0; k < 5; ++k) o[k] = {px[k], py[k], 0, B, G, R, (unsigned char)(k == 4 ? al : 0), 0.5f, 0.5f};
            static const unsigned char T[12] = {0, 1, 4, 0, 4, 2, 1, 3, 4, 4, 3, 2}; for (int k = 0; k < 12; ++k) index[n * 12 + k] = n * 5 + T[k]; if (++n == RAIN_SHOWN) return n;
        }
        first += D.drops;
    }
    return n;
}
