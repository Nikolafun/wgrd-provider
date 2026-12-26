// Roads for the cargo planes (part of cargo.cpp): they land and take off along a road. The game keeps the ways of land vehicles as one block, straight from the map file: circles
// to drive in, then points in the middle of the roads with links from one to the next. Only read here, in the simulation step, with the same result on every computer.
struct Net { const float* node; const WORD* link; int first, last; }; // a point: x, y, radius, first link, ., flags; six words each
static bool Roads(Net& n) {
    const DWORD map = *(DWORD*)WORLD ? *(DWORD*)(*(DWORD*)WORLD + 0x28) : 0, p = map ? *(DWORD*)(map + 0x18 + 4 * 2) : 0; static DWORD told; if (!p) return false; // 2: land vehicles
    { // the block has no sign of its own in memory, but its parts must fit together: a size, the number of points, then the points with 24 bytes each and the links behind them
        DWORD h[8] = {}; const bool in = Rd(p, h, sizeof h); const DWORD all = h[3] & 0xffff, roads = h[3] >> 16; const float size = *(float*)&h[2];
        if (!in || !(size > 1e5f && size < 1e7f) || !all || roads >= all || h[4] < 32 || h[4] > 256 || h[5] - h[4] != 24 * all || h[6] < h[5] || h[7] < h[6]) { if (told != p) Log("roads: none that can be read (%x %x %x %x %x %x %x %x)\r\n", h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7]); told = p; return false; }
        if (told != p) Log("roads: %d points\r\n", (int)(all - roads - 1)); told = p; // no memory of an earlier map: every computer has to come to the same answer
    }
    n.node = (const float*)(p + *(DWORD*)(p + 0x10)); n.link = (const WORD*)(p + *(DWORD*)(p + 0x14)); n.first = *(WORD*)(p + 0xe); n.last = *(WORD*)(p + 0xc) - 1; return n.last > n.first; // the last one is empty
}
static const float* Node(const Net& n, int k) { return n.node + 6 * k; }
static bool Bridge(const Net& n, int k) { return ((const DWORD*)Node(n, k))[5] & 1; }
// The way from point k on, first towards (dx, dy), then always with the smallest turn. It ends where the road ends, turns sharply or has a bridge.
static float Follow(const Net& n, int k, float dx, float dy, float length, Trail& t, float& bend) {
    float done = 0, way[TRAIL][3]; int before = -1; bend = 0; t.n = 0; t.p[t.n][0] = Node(n, k)[0]; t.p[t.n++][1] = Node(n, k)[1];
    while (done < length && t.n < TRAIL) {
        const DWORD* at = (const DWORD*)Node(n, k); const DWORD a = at[3], b = at[3 + 6]; int best = -1; float turn = before < 0 ? 0.5f : 0.86f, bx = 0, by = 0, bl = 0; // cosine
        for (DWORD i = a; i < b && i < a + 16; ++i) { const int j = n.link[i]; if (j <= n.first || j >= n.last || j == before || Bridge(n, j)) continue; float x = Node(n, j)[0] - ((const float*)at)[0], y = Node(n, j)[1] - ((const float*)at)[1]; const float l = Root(x * x + y * y); if (l < 1) continue; x /= l; y /= l; const float c = x * dx + y * dy; bool sharp = false; for (int m = t.n - 2; m >= 0 && done - way[m][2] < 9000; --m) sharp |= x * way[m][0] + y * way[m][1] < 0.8f; if (!sharp && c > turn) { turn = c; best = j; bx = x; by = y; bl = l; } }
        if (best < 0) break; if (before >= 0) bend += 1 - turn; way[t.n - 1][0] = bx; way[t.n - 1][1] = by; done += bl; way[t.n - 1][2] = done;  before = k; k = best; dx = bx; dy = by; t.p[t.n][0] = Node(n, k)[0]; t.p[t.n++][1] = Node(n, k)[1];
    }
    return done;
}
static float Longest(const Trail& t) { float l = 0; for (int i = 1; i < t.n; ++i) { const float x = t.p[i][0] - t.p[i - 1][0], y = t.p[i][1] - t.p[i - 1][1]; l += Root(x * x + y * y); } return l; }
// A place on the way, "far" from its start, and the direction there, both without corners.
static void On(const Trail& t, float far_, float* at) {
    for (int i = 1; i < t.n; ++i) { const float x = t.p[i][0] - t.p[i - 1][0], y = t.p[i][1] - t.p[i - 1][1], l = Root(x * x + y * y); if (far_ <= l || i == t.n - 1) { const float f = l > 1 ? far_ / l : 0; at[0] = t.p[i - 1][0] + x * f; at[1] = t.p[i - 1][1] + y * f; return; } far_ -= l; }
    at[0] = t.p[0][0]; at[1] = t.p[0][1];
}
static void Smooth(const Trail& t, float far_, float full, float* at, float* way) { // the window gets smaller towards the ends, so that the way starts and stops exactly there
    float a[2], b[2], s[2] = {}, w = far_ < full - far_ ? far_ : full - far_; w = Clamp(w / 2, 0, 2000); for (int i = -2; i <= 2; ++i) { float q[2]; On(t, far_ + w * i, q); s[0] += q[0] * 0.2f; s[1] += q[1] * 0.2f; } at[0] = s[0]; at[1] = s[1];
    On(t, Clamp(far_ - 6000, 0, full - 7000), a); On(t, Clamp(far_ + 6000, 7000, full), b); const float x = b[0] - a[0], y = b[1] - a[1], l = Root(x * x + y * y); if (l > 1) { way[0] = x / l; way[1] = y / l; }
}
// Where does a plane land that shall stop at (x, y)? The road place close by with the longest, straightest way in front of it. (wx, wy): the wanted direction, strong: chosen by the player.
static bool RoadLanding(DWORD o, float x, float y, float wx, float wy, bool strong, Trail& out) {
    Net n; if (!Roads(n)) return false; const float CLOSE_BY = 110000, NEED = 38000, WANT = 52000; float best = 1e9f; Trail t; int tried = 0; bool found = false;
    for (int k = n.first + 1; k < n.last; ++k) {
        const float* q = Node(n, k); const float ex = q[0] - x, ey = q[1] - y; if (ex > CLOSE_BY || ex < -CLOSE_BY || ey > CLOSE_BY || ey < -CLOSE_BY) continue; const float far_ = Root(ex * ex + ey * ey); if (far_ > CLOSE_BY || Bridge(n, k) || far_ / 7000 >= best || !FreeGround(o, q[0], q[1])) continue;
        const DWORD a = ((const DWORD*)q)[3], b = ((const DWORD*)q)[3 + 6]; for (DWORD i = a; i < b && i < a + 8 && tried < 3000; ++i) { // the way back from the stop, for each road that ends or passes here
            const int j = n.link[i]; if (j <= n.first || j >= n.last) continue; float dx = Node(n, j)[0] - q[0], dy = Node(n, j)[1] - q[1]; const float l = Root(dx * dx + dy * dy); if (l < 1) continue; dx /= l; dy /= l; ++tried;
            float bend; const float full = Follow(n, k, dx, dy, WANT, t, bend); if (full < NEED) continue; const float* e = t.p[t.n - 1]; float inx = t.p[t.n - 2][0] - e[0], iny = t.p[t.n - 2][1] - e[1]; const float il = Root(inx * inx + iny * iny); if (il < 1) continue; inx /= il; iny /= il; // the direction at touch-down
            const float bad = far_ / 7000 + bend * 9 + (full < WANT ? (WANT - full) / 5000 : 0) + (strong ? 9 : 4) * (1 - (inx * wx + iny * wy)) + 0.5f * Rise(e[0], e[1], -inx, -iny, Ground(e[0], e[1]));
            if (bad < best) { best = bad; found = true; out.n = t.n; for (int m = 0; m < t.n; ++m) { out.p[m][0] = t.p[t.n - 1 - m][0]; out.p[m][1] = t.p[t.n - 1 - m][1]; } }
        }
    }
    static int said; if (++said <= 60) Log("roads: %s, %d ways looked at, %d long, stops %d from the click\r\n", found ? "lands on a road" : "no road for a landing here", tried, found ? (int)Longest(out) : 0, found ? (int)Root((out.p[out.n - 1][0] - x) * (out.p[out.n - 1][0] - x) + (out.p[out.n - 1][1] - y) * (out.p[out.n - 1][1] - y)) : 0); return found;
}
// A plane that stands on a road takes off along it.
static bool RoadTakeoff(float x, float y, float hx, float hy, Trail& out) {
    Net n; if (!Roads(n)) return false; int k = -1; float best = 3000.0f * 3000.0f; for (int i = n.first + 1; i < n.last; ++i) { const float ex = Node(n, i)[0] - x, ey = Node(n, i)[1] - y, e = ex * ex + ey * ey; if (e < best && !Bridge(n, i)) { best = e; k = i; } } if (k < 0) return false;
    float bend = 0, back = 0; Trail t; const float ahead = Follow(n, k, hx, hy, RUN + 6000, out, bend), behind = Follow(n, k, -hx, -hy, RUN + 6000, t, back); if (behind - back * 20000 > ahead - bend * 20000 + 15000) { out = t; bend = back; return behind > RUN * 0.8f; } return ahead > RUN * 0.8f;
}
