// Lights in towns and villages at night, as soft points in screen pixels. No game code in here: the preview draws the same lights.
// A light is a small bright core with a faint halo, white in the middle and clear at the edge. Every light has its own colour, its own time to go on in the
// evening and, for many, a time to go off at night.
#pragma once
struct Lamp3 { float p[3]; unsigned char own, hue, seen, wall[16]; }; /* wall: for 16 directions how steep one has to look down to see it over the houses, tangent * 32 */ // place in the world; own: 0..255, its place in the order of the evening; seen: 0 hidden by a hill .. 255
struct LampView { float right[4], up[4], away[4]; float width, height; }; // x, y and distance of a place p: right * p, up * p, away * p; -1..1 at the edges after division
static const float LAMP_METRE = 215; static const int LAMPS = 7000, LAMPS_SHOWN = 2600, LAMP_POINTS = 14, LAMP_NUMBERS = 36;
static float LampShare(float hour) { // how many of the lights are on
    const float h = hour < 12 ? hour + 24 : hour; // 12 .. 36
    if (h < 18.6f || h > 30.6f) return 0; if (h < 20.4f) return (h - 18.6f) / 1.8f; if (h < 23) return 1; if (h < 25.5f) return 1 - 0.5f * (h - 23) / 2.5f; if (h < 28.8f) return 0.5f; if (h < 29.6f) return 0.5f + 0.2f * (h - 28.8f) / 0.8f; return 0.7f * (30.6f - h);
}
static int LampBuild(const Lamp3* l, int count, const LampView& v, float share, float dim, const unsigned char* clear, RainPoint* out, unsigned* index, int& wanted) { // returns the lights drawn; wanted: how many would be on the screen
    static float round_[8][2]; if (!round_[0][0]) { static const float C[8][2] = {{1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f}, {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}}; for (int i = 0; i < 8; ++i) for (int k = 0; k < 2; ++k) round_[i][k] = C[i][k]; }
    static const unsigned char HUE[4][3] = {{255, 208, 92}, {255, 194, 66}, {255, 221, 124}, {255, 236, 178}}; // warm, lamps of a street, windows, pale
    const float hw = v.width / 2, hh = v.height / 2, focal = hh * RainRoot(v.up[0] * v.up[0] + v.up[1] * v.up[1] + v.up[2] * v.up[2]); static int before = 0; const float keep = before > LAMPS_SHOWN ? (float)LAMPS_SHOWN / before : 1; int n = 0; wanted = 0;
    for (int i = 0; i < count; ++i) {
        const Lamp3& a = l[i]; float on = (share - a.own / 256.0f) * 12; if (on <= 0 || a.seen < 6 || !clear[i]) continue; if (on > 1) on = 1;
        const float d = v.away[0] * a.p[0] + v.away[1] * a.p[1] + v.away[2] * a.p[2] + v.away[3]; if (d < 3000) continue; if (d > 550000) { const float part = 0.12f + 0.88f * 550000 / d, luck = ((i * 1597334677u) >> 8) * (1 / 16777216.0f), more = (part - luck) * 10; if (more <= 0) continue; if (more < 1) on *= more; } /* from high up fewer of them, or a town is one bright blot */ const float x = hw + hw * (v.right[0] * a.p[0] + v.right[1] * a.p[1] + v.right[2] * a.p[2] + v.right[3]) / d; if (x < -40 || x > v.width + 40) continue;
        const float y = hh - hh * (v.up[0] * a.p[0] + v.up[1] * a.p[1] + v.up[2] * a.p[2] + v.up[3]) / d; if (y < -40 || y > v.height + 40) continue; ++wanted; if (((i * 2654435761u) >> 8) * (1 / 16777216.0f) > keep || n >= LAMPS_SHOWN) continue;
        const float metre = LAMP_METRE * focal / d, far_ = d / (LAMP_METRE * 9000), mist = 1 / (1 + far_ * far_), s = on * a.seen / 255.0f * dim * mist;
        float core = metre * 0.55f, halo = metre * 5.5f, ca = 1.0f * s, ha = 0.27f * s; const float least = v.height * 0.0019f, small_ = v.height * 0.0045f, most = v.height * 0.075f; if (core < least) { ca *= 0.35f + 0.65f * core / least; core = least; } if (halo < small_) { ha *= 0.6f + 0.4f * halo / small_; halo = small_; } if (halo > most) halo = most; if (core > most * 0.16f) core = most * 0.16f;
        const unsigned char *c = HUE[a.hue & 3], cA = (unsigned char)(ca * 255), hA = (unsigned char)(ha * 255 + 0.5f); if (cA < 6) continue; RainPoint* o = out + n * LAMP_POINTS; unsigned* q = index + n * LAMP_NUMBERS; const unsigned b = n * LAMP_POINTS;
        o[0] = {x, y, 0, c[2], c[1], c[0], hA, 0.5f, 0.5f}; for (int k = 0; k < 8; ++k) o[1 + k] = {x + halo * round_[k][0], y + halo * round_[k][1], 0, c[2], c[1], c[0], 0, 0.5f, 0.5f};
        auto pale = [](unsigned char z) { return (unsigned char)(z + (255 - z) * 0.42f); }; o[9] = {x, y, 0, pale(c[2]), pale(c[1]), pale(c[0]), cA, 0.5f, 0.5f}; for (int k = 0; k < 4; ++k) o[10 + k] = {x + core * 1.9f * round_[k * 2][0], y + core * 1.9f * round_[k * 2][1], 0, c[2], c[1], c[0], 0, 0.5f, 0.5f};
        for (int k = 0; k < 8; ++k) { q[k * 3] = b; q[k * 3 + 1] = b + 1 + k; q[k * 3 + 2] = b + 1 + (k + 1) % 8; } for (int k = 0; k < 4; ++k) { q[24 + k * 3] = b + 9; q[25 + k * 3] = b + 10 + k; q[26 + k * 3] = b + 10 + (k + 1) % 4; } ++n;
    }
    before = wanted; return n;
}
