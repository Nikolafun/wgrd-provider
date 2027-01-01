#include "common.h"
#include "arrows.h"
// Cargo planes. In the mod they are transport helicopters, so the game's own orders work: move, land, load, unload. This
// file only replaces the way they move: they roll before they lift off, never hover (they circle), and land with an
// approach, a touch-down and a roll that ends exactly where the game wants the unit to stand.
// The game's state machine stays in charge. We read its current target and set the same "done" mark that its own flight
// code sets. Runs only inside the simulation step (0.2 s), with simulation values and basic arithmetic.
// A plane is recognised by its flying height (LowAltitudeFlyingAltitude in the NDF data), given in wgrd_data\cargo.txt.
namespace cargo {
static bool CanJump(DWORD unit);
static void AtBase(struct Plane& p, DWORD o); static void Runways(); static DWORD CompanyModule(DWORD id);
static const float RUN_IN = 110000; // slow down from here on before a paradrop
static const DWORD STEP_SLOT = 0x19ba3fcu + 31 * 4, STEP_FN = 0xcf1670u, STATE_FN = 0xcd7110u, WRITE_FN = 0xcd1ab0u, UNIT_FN = 0xb9c4b0u;
static const DWORD GROUND_FN = 0xbb0ec0u, FREE_FN = 0xae3300u, TIME_FN = 0xbb04d0u, WORLD = 0x201d31cu, CLOCK = 0x201d318u;
struct Out { float move[2], height, speed[3], pad[2], rot[4], spin[3], end; }; // what the game's flight code returns, in units of 215
static_assert(offsetof(Out, rot) == 0x20 && offsetof(Out, spin) == 0x30, "helicopter result layout");
struct Target { DWORD vt; BYTE vertical, done; WORD pad; float speed, dir[2]; DWORD a, b, c; float (*point)[3]; DWORD count; };
static_assert(offsetof(Target, point) == 0x20 && offsetof(Target, count) == 0x24, "helicopter target layout");
static const float DT = 0.2f, CUT = -0.3f, UNIT = 215.0f, TURN = 0.14f, FINAL_SLOPE = 0.17f, RUN = 60000.0f, STOP_RUN = 52000.0f, FINAL = 85000.0f, SLOW = 14000.0f, REACHED = 15000.0f, ORBIT = 48000.0f;
enum Mode { GROUND, ROLL, CLIMB, FLY, CIRCUIT, APPROACH, ROLLOUT };
static const char* const NAME[] = {"on the ground", "takeoff", "climbing", "flying", "landing circuit", "approach", "touch-down"};
static const int TRAIL = 40; struct Trail { int n; float p[TRAIL][2]; }; // places of a way along a road
struct Plane { DWORD o, unit; int seen; bool air; Mode mode; float hx, hy, speed, pitch, bank, dx, dy, tx, ty, side, brake, ax, ay; bool circling, away, high; int tries, step; float at[3]; float ex, ey, gx, gy; bool goal, chosen; float nx, ny, vx, vy; DWORD stamp; bool landing; int hold; bool road, fresh, base, may; float run, full, taxi; Trail trail; bool drop, jumping; int next; DWORD name; int born, may_at; struct Before { int step; Mode mode; bool base, may, fresh; float x, y; } before; };
static Plane P[64]; static bool Here(const Plane& q) { const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); return q.o && now >= q.seen && now - q.seen < 3; } /* it moved in this step or the last one. The memory of a plane that is gone holds something else on every computer */ static float g_height, g_high, g_wheels; static int g_said;

static float Root(float v) { return v > 0 ? __builtin_sqrtf(v) : 0; }
static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float Abs(float v) { return v < 0 ? -v : v; }
static void Mul(const float* a, const float* b, float* o) {
    float w = a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3], x = a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2];
    float y = a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1], z = a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0]; o[0] = w; o[1] = x; o[2] = y; o[3] = z;
}
static void Half(float c, float s, float& w, float& v) {
    if (c >= 0) { w = Root((1 + c) * 0.5f); v = s / (2 * w); } else { v = Root((1 - c) * 0.5f); if (s < 0) v = -v; w = s / (2 * v); }
}
static void Turned(float hx, float hy, float pitch, float bank, float* rot) { // same as in airfield.cpp
    float y[4] = {}, p[4] = {}, b[4] = {}, t[4], v; Half(hx, hy, y[0], y[3]);
    Half(Root(1 - pitch * pitch), pitch, p[0], v); p[2] = -v; Half(Root(1 - bank * bank), bank, b[0], v); b[1] = -v; Mul(y, p, t); Mul(t, b, rot);
}
static const float DIR[16][2] = {{1,0},{0.92387953f,0.38268343f},{0.70710678f,0.70710678f},{0.38268343f,0.92387953f},{0,1},{-0.38268343f,0.92387953f},{-0.70710678f,0.70710678f},{-0.92387953f,0.38268343f},
    {-1,0},{-0.92387953f,-0.38268343f},{-0.70710678f,-0.70710678f},{-0.38268343f,-0.92387953f},{0,-1},{0.38268343f,-0.92387953f},{0.70710678f,-0.70710678f},{0.92387953f,-0.38268343f}};

// --- the game
static float& At(DWORD o, int offset) { return *(float*)(o + offset); }
static float Ground(float x, float y) { float at[3] = {x, y, 0}; return ((float (__fastcall*)(DWORD, void*, const float*, DWORD))GROUND_FN)(*(DWORD*)WORLD, nullptr, at, 0); }
static DWORD NetName(DWORD id); static bool Real(const Plane& q) { return q.name >= 0xc0000000u; } // not one that is only shown while a player places it, on his computer alone
// The planes are moved one after the other, and which one comes first differs from computer to computer. So what one plane sees of another is always how that one was before this step, whether it has moved in it or not.
static Plane::Before Now_(const Plane& q) { return {*(int*)(*(DWORD*)CLOCK + 0xd0), q.mode, q.base, q.may && q.may_at < *(int*)(*(DWORD*)CLOCK + 0xd0), q.fresh && q.born < *(int*)(*(DWORD*)CLOCK + 0xd0), At(q.o, 0x174), At(q.o, 0x178)}; }
static Plane::Before Was(const Plane& q) { return q.before.step == *(int*)(*(DWORD*)CLOCK + 0xd0) ? q.before : Now_(q); }
static bool FreeGround(DWORD o, float x, float y) { float at[3] = {x, y, 0}; return ((bool (__fastcall*)(DWORD, void*, const float*, DWORD))FREE_FN)(o + 0x1e8, nullptr, at, 3); } // no wood, house or water for this unit
static bool OnMap(float x, float y) { const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4); return x > m[0] && y > m[1] && x < m[2] && y < m[3]; }
static bool IsCargo(DWORD o) { DWORD u = ((DWORD (__cdecl*)(DWORD))UNIT_FN)(o + 8), d = u ? *(DWORD*)(u + 4) : 0; if (!d) return false; float off = *(float*)(d + 0x18) - g_height; return off > -0.5f && off < 0.5f; }
static void Write(DWORD o, const Plane& p, float x, float y, float z) {
    alignas(16) Out r = {}; float level = Root(1 - p.pitch * p.pitch);
    r.move[0] = (x - At(o, 0x174)) / UNIT; r.move[1] = (y - At(o, 0x178)) / UNIT; r.height = z / UNIT;
    r.speed[0] = p.hx * p.speed * level / UNIT; r.speed[1] = p.hy * p.speed * level / UNIT; r.speed[2] = p.speed * p.pitch / UNIT;
    if (p.mode == GROUND || p.mode == ROLL || p.mode == ROLLOUT) r.speed[2] = 0;
    Turned(p.hx, p.hy, p.pitch, p.bank, r.rot);
    // A place or direction that is not a number goes into every effect of the plane, and the game's tree of things in the world breaks (crash of 29 Dec, step 3343)
    const float* f = r.move; for (int i = 0; i < 16; ++i) if (i != 6 && i != 7 && !(f[i] > -1e8f && f[i] < 1e8f)) { static int said; if (++said <= 20) Log("CARGO %08x NOT A NUMBER %d: mode %d, to %d,%d,%d, heading %d %d, pitch %d, bank %d, speed %d\r\n", o, i, p.mode, (int)x, (int)y, (int)z, (int)(p.hx * 1000), (int)(p.hy * 1000), (int)(p.pitch * 1000), (int)(p.bank * 1000), (int)p.speed); return; }
    ((void (__fastcall*)(DWORD, void*, const Out*))WRITE_FN)(o, nullptr, &r);
}
static void Say(const Plane& p, DWORD o, const char* what) { if (++g_said <= 3000) Log("CARGO %08x %s at %d,%d height %d speed %d\r\n", o, what, (int)At(o, 0x174), (int)At(o, 0x178), (int)(At(o, 0x17c) - Ground(At(o, 0x174), At(o, 0x178))), (int)p.speed); }
static void To(Plane& p, DWORD o, Mode m) { p.mode = m; p.step = 0; Say(p, o, NAME[m]); }

// How bad is a strip that starts at (x, y) and runs along (dx, dy)? Woods and houses count most, then bumps, slope and map edge.
static float Strip(DWORD o, float x, float y, float dx, float dy, float length) {
    float bad = 0, first = Ground(x, y), before = first;
    for (int i = 1; i <= 8; ++i) {
        float a = length * i / 8, px = x + dx * a, py = y + dy * a, g = Ground(px, py); if (!OnMap(px, py)) { bad += 20; continue; }
        if (!FreeGround(o, px, py)) bad += 4;
        bad += Abs(g - before) / 800; before = g;
    }
    return bad + Abs(before - first) / 1500;
}
static float Rise(float x, float y, float dx, float dy, float z) { // hills in the way of the climb or the approach
    float bad = 0; for (int i = 1; i <= 6; ++i) { float a = 30000.0f * i, over = Ground(x + dx * a, y + dy * a) + 1500 - (z + a * FINAL_SLOPE); if (over > 0) bad += over / 500; if (!OnMap(x + dx * a, y + dy * a)) bad += 3; } return bad;
}
#include "roads.h"
#include "runway.h"
static void Align(Plane& p) { // the approach goes to the start of the way along the road; its line is the direction there
    p.full = Longest(p.trail); p.run = 0; float at[2], way[2] = {p.dx, p.dy}; Smooth(p.trail, 0, p.full, at, way); p.dx = way[0]; p.dy = way[1]; p.tx = at[0] + way[0] * STOP_RUN; p.ty = at[1] + way[1] * STOP_RUN;
}
static void Steer(Plane& p, const float* way) { // the nose follows the road, but not in jumps
    float s = p.hx * way[1] - p.hy * way[0]; if (p.hx * way[0] + p.hy * way[1] < 0) s = s < 0 ? -1.0f : 1.0f; s = Clamp(s, -0.1f, 0.1f); const float c = Root(1 - s * s), nx = p.hx * c - p.hy * s, ny = p.hy * c + p.hx * s, l = Root(nx * nx + ny * ny); p.hx = nx / l; p.hy = ny / l;
}
static int MyRunway(DWORD o, float x, float y); // a runway of the same player close by, or -1
static bool RunwayBusy(const Plane& p, DWORD o, float x, float y) { // another plane is on its way to the take-off there
    const int k = MyRunway(o, x, y); if (k < 0) return false; if (p.may_at >= *(int*)(*(DWORD*)CLOCK + 0xd0)) return true; /* one step later, so that all who want to go now are known */
    for (const auto& q : P) if (Here(q) && Real(q) && &q != &p) { const Plane::Before b = Was(q); if (!(b.mode == ROLL && b.base) && !(b.mode == GROUND && b.may && q.name < p.name)) continue; float a, s; Along(g_runway[k], b.x, b.y, a, s); if (Abs(a) < 70000 && Abs(s) < 50000) return true; } return false; // of several that wait the one with the lowest number in the network goes first
}
static void PickTakeoff(Plane& p, DWORD o, float x, float y) {
    const int k = MyRunway(o, x, y); p.base = k >= 0 && RunwayTrail(g_runway[k], x, y, p.trail, p.taxi); if (p.base) { p.road = true; Align(p); p.side = 0; return; }
    p.road = RoadTakeoff(x, y, p.hx, p.hy, p.trail); if (p.road) { Align(p); const float ex = x - (p.tx - p.dx * STOP_RUN), ey = y - (p.ty - p.dy * STOP_RUN); p.run = Clamp(ex * p.dx + ey * p.dy, -5000, 5000); p.side = ey * p.dx - ex * p.dy; return; }
    float best = 1e9f; p.dx = p.hx; p.dy = p.hy;
    for (int i = -1; i < 16; ++i) {
        float dx = i < 0 ? p.hx : DIR[i][0], dy = i < 0 ? p.hy : DIR[i][1], bad = Strip(o, x, y, dx, dy, RUN) + Rise(x + dx * RUN, y + dy * RUN, dx, dy, Ground(x, y)) + 2 * (1 - (dx * p.hx + dy * p.hy));
        if (bad < best) { best = bad; p.dx = dx; p.dy = dy; }
    }
}
static void PickLanding(Plane& p, DWORD o, float x, float y) { // (x, y): the plane now
    float best = 1e9f, lx = p.tx - x, ly = p.ty - y, l = Root(lx * lx + ly * ly); const bool away = l > 130000; if (away) { lx /= l; ly /= l; } else { lx = -p.hx; ly = -p.hy; }
    for (int i = -1; i < 16; ++i) { // straight in if it is far away; otherwise fly on, turn round and come back
        float dx = i < 0 ? lx : DIR[i][0], dy = i < 0 ? ly : DIR[i][1];
        float bad = Strip(o, p.tx, p.ty, -dx, -dy, STOP_RUN) + Rise(p.tx - dx * STOP_RUN, p.ty - dy * STOP_RUN, -dx, -dy, Ground(p.tx, p.ty)) + (away ? 7 : 2) * (1 - (dx * lx + dy * ly));
        if (bad < best) { best = bad; p.dx = dx; p.dy = dy; }
    }
}
// Turns towards a point. A point inside the turning circle cannot be reached: fly straight on until it can.
static void Steer(Plane& p, DWORD o, float wx, float wy, bool point, float rate) {
    if (!OnMap(At(o, 0x174) + p.hx * 60000, At(o, 0x178) + p.hy * 60000)) point = false; // map edge ahead: turn now
    float n = Root(wx * wx + wy * wy), s = 0;
    if (n > 1) {
        float cross = (p.hx * wy - p.hy * wx) / n, dot = (p.hx * wx + p.hy * wy) / n, r = p.speed * DT / rate, side = cross >= 0 ? 1.0f : -1.0f, cx = wx + p.hy * r * side, cy = wy - p.hx * r * side;
        if (!point || n > 2.6f * r || dot > 0.97f) p.away = false; else if (cx * cx + cy * cy < 0.94f * r * r) p.away = true; // then keep straight until there is room for the whole turn
        if (!p.away) s = dot > 0 ? Clamp(cross, -rate, rate) : side * rate;
    }
    float c = Root(1 - s * s), nx = p.hx * c - p.hy * s, ny = p.hy * c + p.hx * s, l = Root(nx * nx + ny * ny); p.hx = nx / l; p.hy = ny / l;
    p.bank += (Clamp(s / TURN * 0.55f, -0.65f, 0.65f) - p.bank) * 0.32f;
}
static void Fly(Plane& p, DWORD o, float want, float height, bool low, float most) { // one step through the air
    const float above = p.high && p.mode == FLY ? g_high : g_height; // the altitude button
    float x = At(o, 0x174), y = At(o, 0x178), z = At(o, 0x17c); p.speed += Clamp(want - p.speed, -1000, 1000);
    if (!low) for (int i = 0; i < 4; ++i) { float g = Ground(x + p.hx * 25000 * i, y + p.hy * 25000 * i) + above; if (i == 0 || g > height) height = g; }
    float slope = Clamp((height - z) / (p.speed * (low ? 0.6f : 2.0f)), -0.3f, most); p.pitch += (slope - p.pitch) * 0.5f;
    float level = Root(1 - p.pitch * p.pitch); x += p.hx * p.speed * DT * level; y += p.hy * p.speed * DT * level; z += p.speed * DT * p.pitch;
    float floor = Ground(x, y) + At(o, 0x1c4); if (z < floor) z = floor; Write(o, p, x, y, z);
}
static void Wheels(Plane& p, DWORD o, float x, float y) { // one step on the ground
    float slope = (Floor(x + p.hx * 2500, y + p.hy * 2500) - Floor(x - p.hx * 2500, y - p.hy * 2500)) / 5000; p.pitch += (Clamp(slope, -0.2f, 0.2f) - p.pitch) * 0.5f; p.bank *= 0.5f;
    Write(o, p, x, y, Floor(x, y) + At(o, 0x1c4));
}

// The turn before the approach goes to the side where the plane is, or to the other one if that would leave the map.
static void Side(Plane& p, float off) {
    p.side = off >= 0 ? 1.0f : -1.0f; const float back = STOP_RUN + FINAL, w = 2.1f * SLOW * DT / TURN * p.side, x = p.tx - back * p.dx, y = p.ty - back * p.dy;
    if (!OnMap(x - w * p.dy, y + w * p.dx) && OnMap(x + w * p.dy, y - w * p.dx)) p.side = -p.side;
}
// --- Landing arrows. Drawing only: this part reads the flight and never changes it, so it cannot disturb multiplayer.
// The movement step writes down where a plane will land. The game's own path drawer shows it, in its own update call.
struct Path { float from[3], to[3]; BYTE color[4]; float wait, grow, fade, size, delay; BYTE start, owned; WORD pad; }; // what its "create" takes
static_assert(offsetof(Path, wait) == 0x1c && offsetof(Path, start) == 0x30, "path drawer parameters");
struct Mark { DWORD o, unit; int seen; bool changed; Path path[2]; DWORD manager, drawer[2]; };
static Mark K[64]; static CRITICAL_SECTION g_lock; static bool g_arrows, g_told; typedef void (__fastcall *DrawFn)(DWORD manager, void* edx, float time); static const DWORD DRAW_CALL = 0xbb3e56u, DRAW_FN = 0xb47330u;
static void Line(Path& a, float x0, float y0, float z0, float x1, float y1, float z1) {
    float up = 0; for (int i = 0; i <= 8; ++i) { float t = i / 8.0f, over = Ground(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t) - (z0 + (z1 - z0) * t); if (over > up) up = over; } // over the bumps
    memset(&a, 0, sizeof a); a.from[0] = x0; a.from[1] = y0; a.from[2] = z0 + up + 350; a.to[0] = x1; a.to[1] = y1; a.to[2] = z1 + up + 350;
    a.color[0] = 120; a.color[1] = 255; a.color[2] = 150; a.color[3] = 255; a.wait = -2; a.grow = a.fade = a.size = a.delay = -1; a.start = a.owned = 1; // wait -2: until it is removed
}
static void Lines(Path* n, float tx, float ty, float dx, float dy) { // way down and roll-out
    float sx = tx - dx * STOP_RUN, sy = ty - dy * STOP_RUN, high = 60000, z0 = Ground(sx, sy), z1 = Ground(tx, ty);
    Line(n[0], sx - dx * high, sy - dy * high, z0 + high * FINAL_SLOPE, sx, sy, z0); Line(n[1], sx, sy, z0, tx, ty, z1);
}
// The player holds the mouse button and pulls: place, direction. Shown at once, before any order is given.
static const float PULL = 12000; static struct { bool on, held; float x, y, dx, dy; } g_drag; static Mark g_pull;
static void Show(const Plane& p, DWORD o) { // called in every step of a landing
    if (!g_arrows) return; Mark* k = nullptr;
    EnterCriticalSection(&g_lock);
    for (auto& m : K) if (m.o == o && m.unit == p.unit) k = &m;
    if (!k) for (auto& m : K) if (!m.o && !m.drawer[0] && !m.drawer[1]) { k = &m; k->o = o; k->unit = p.unit; k->changed = true; memset(k->path, 0, sizeof k->path); break; }
    if (k) {
        Path n[2]; Lines(n, p.tx, p.ty, p.dx, p.dy); if (p.road && p.trail.n > 1) { const float *s = p.trail.p[0], *e = p.trail.p[p.trail.n - 1]; Line(n[1], s[0], s[1], Ground(s[0], s[1]), e[0], e[1], Ground(e[0], e[1])); }
        if (memcmp(n, k->path, sizeof n)) { memcpy(k->path, n, sizeof n); k->changed = true; } k->seen = p.seen;
    }
    LeaveCriticalSection(&g_lock);
}
static bool Own(DWORD unit) { // the game's own check: side that owns the unit, side of the local player
    if (!((DWORD (__fastcall*)(DWORD*, void*))0xb006d0u)(&unit, nullptr)) return false;
    DWORD side = ((DWORD (__cdecl*)(DWORD*))0xb9c650u)(&unit), me = *(DWORD*)(*(DWORD*)WORLD + 0x64); if (!g_told) { g_told = true; Log("arrows: first owner %08x, you are %08x\r\n", side, me); } return side && side == me;
}
static void Remove(Mark& m, DWORD manager) {
    for (auto& d : m.drawer) { // only if the drawer still exists: a new battle has a new, empty list
        if (d && m.manager == manager) { DWORD* list = *(DWORD**)(manager + 0x14); for (DWORD i = 0, n = *(DWORD*)(manager + 0x18); i < n; ++i) if (list[i] == d) { ((void (__fastcall*)(DWORD, void*))*(DWORD*)(*(DWORD*)d + 4))(d, nullptr); break; } }
        d = 0;
    }
}
static DWORD Create(DWORD manager, const Path& a) {
    DWORD name = 0; ((void* (__fastcall*)(DWORD*, void*, const char*))0x4e6b00u)(&name, nullptr, "direct_path_order"); // the arrow of a normal move order
    DWORD d = ((DWORD (__fastcall*)(DWORD, void*, DWORD*, const Path*))0xb44c40u)(manager, nullptr, &name, &a); ((void (__fastcall*)(DWORD*, void*))0x4f9270u)(&name, nullptr); return d;
}
static void __fastcall Draw(DWORD manager, void* edx, float time) {
    static bool first; if (!first) { first = true; Log("arrows: the game draws paths\r\n"); }
    if (*(DWORD*)CLOCK && *(DWORD*)WORLD) {
        int now = *(int*)(*(DWORD*)CLOCK + 0xd0); EnterCriticalSection(&g_lock);
        for (auto& m : K) {
            if (m.o && (now < m.seen || now - m.seen > 5)) { Remove(m, manager); m.o = 0; } // landed, cancelled, shot down or a new battle
            if (!m.o || !m.changed) continue;
            Remove(m, manager); m.changed = false; m.manager = manager; if (!Own(m.unit)) continue;
            for (int i = 0; i < 2; ++i) m.drawer[i] = Create(manager, m.path[i]); if (++g_said <= 3000) Log("arrow for unit %08x: %08x %08x\r\n", m.unit, m.drawer[0], m.drawer[1]);
        }
        static float ox, oy; const bool show = g_drag.held && g_drag.on; // a new pair only after a visible change of direction
        if ((g_pull.drawer[0] || g_pull.drawer[1]) && (!show || g_pull.manager != manager || g_drag.dx * ox + g_drag.dy * oy < 0.9985f)) Remove(g_pull, manager);
        if (show && !g_pull.drawer[0] && !g_pull.drawer[1]) { ox = g_drag.dx; oy = g_drag.dy; g_pull.manager = manager; Lines(g_pull.path, g_drag.x, g_drag.y, ox, oy); for (int i = 0; i < 2; ++i) g_pull.drawer[i] = Create(manager, g_pull.path[i]); }
        LeaveCriticalSection(&g_lock);
    }
    ((DrawFn)DRAW_FN)(manager, edx, time);
}
static void Arrows() {
    BYTE b[5]; DWORD old; if (!Rd(DRAW_CALL, b, 5) || b[0] != 0xe8 || *(DWORD*)(b + 1) != DRAW_FN - (DRAW_CALL + 5) || !VirtualProtect((void*)DRAW_CALL, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("arrows off: unexpected game version\r\n"); return; }
    InitializeCriticalSection(&g_lock); Watched(&g_lock, "cargo"); g_arrows = true; *(DWORD*)(DRAW_CALL + 1) = (DWORD)&Draw - (DRAW_CALL + 5); VirtualProtect((void*)DRAW_CALL, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)DRAW_CALL, 5); Log("arrows on\r\n");
}

static void Preview(const Plane& p, DWORD o, float x, float y);
// Landing directions chosen by players. They arrive inside the orders, in the same step on every computer.
static bool Jump_(Plane& p, float x, float y, float z, const float* end);
static struct Course { DWORD stamp; int at; float x, y, dx, dy; bool drop; } g_course[64]; static DWORD g_stamp;
static const Course* Find(float x, float y) { // newest order for this place; planes of a group get places next to each other
    int now = *(int*)(*(DWORD*)CLOCK + 0xd0); const Course* r = nullptr;
    for (auto& c : g_course) { if (!c.stamp || c.at > now) continue; float d = now - c.at < 50 ? 60000.0f : 3000.0f; if (Abs(c.x - x) < d && Abs(c.y - y) < d && (!r || c.stamp > r->stamp)) r = &c; } return r;
}
// A plane on the ground only takes off when the player means it: two clicks on the map one right after the other, or "Unload" / "Land" and a place. A single click and the
// orders the game makes itself (a unit that wants to board calls its transporter) leave it where it is. Exec sees every order in the same step on every computer.
static struct Call_ { DWORD unit; int at; float x, y; bool go; } g_call[64];
static void Called(DWORD unit, float x, float y, bool place) {
    const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); Call_* c = nullptr; for (auto& t : g_call) if (t.at && t.unit == unit && t.at <= now) c = &t; const bool again = c && now - c->at <= 5 && Abs(c->x - x) < 40000 && Abs(c->y - y) < 40000;
    if (!c) for (auto& t : g_call) if (!c && (!t.at || t.at > now || now - t.at > 100)) c = &t; if (!c) return; *c = {unit, now ? now : 1, x, y, place || again};
}
static bool Allowed(DWORD unit) { const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); for (auto& t : g_call) if (t.at && t.unit == unit && t.go && t.at <= now && now - t.at < 100) { t.go = false; return true; } return false; }
static void Move(Plane& p, DWORD o, int state, Target* t, float cruise) {
    float x = At(o, 0x174), y = At(o, 0x178); const float gear = At(o, 0x1c4);
    const bool goal = t && t->count && t->point; const float* end = goal ? t->point[t->count - 1] : nullptr; // "Unload" or "Land" and a click: the game sends the plane there and lets it land afterwards, so it would always have to turn round. Our plane lands on that place right away.
    const bool early = goal && state == 11 && p.landing && t->speed != 0 && p.nx == end[0] && p.ny == end[1], land = goal && (state == 8 || early); if (early) t->done = 0;
    if (t && !goal && state != 11) t->done = 1; // "stop here" and "turn on the spot": nothing a plane could do
    if (p.mode == GROUND) {
        if (land && Abs(end[0] - x) < 6000 && Abs(end[1] - y) < 6000) { t->done = 1; p.may = false; Wheels(p, o, x, y); return; } // already there
        if (!goal && p.hold > 0) { --p.hold; Wheels(p, o, x, y); return; } // the order to land or unload comes in a moment
        if (!p.may && Allowed(p.unit)) { p.may = true; p.may_at = *(int*)(*(DWORD*)CLOCK + 0xd0); Say(p, o, "may take off"); }
        if (!p.may) { if (t) t->done = 1; p.nx = p.ny = -1e9f; Wheels(p, o, x, y); return; }
        if (RunwayBusy(p, o, x, y)) { Wheels(p, o, x, y); return; }
        p.may = false;
        p.landing = false; p.nx = p.ny = -1e9f; p.hold = 0;
        PickTakeoff(p, o, x, y); To(p, o, ROLL);
    }
    if (p.mode == ROLL) {
        float cross = p.hx * p.dy - p.hy * p.dx, dot = p.hx * p.dx + p.hy * p.dy;
        if (dot < 0.9995f && p.speed < 3000 && !(p.road && p.speed > 0)) { float s = dot > 0 ? Clamp(cross, -0.06f, 0.06f) : cross >= 0 ? 0.06f : -0.06f, c = Root(1 - s * s), nx = p.hx * c - p.hy * s, ny = p.hy * c + p.hx * s, l = Root(nx * nx + ny * ny); p.hx = nx / l; p.hy = ny / l; p.speed = 0; }
        else if (p.base) { p.speed += SLOW * SLOW / (2 * PUSH) * DT; if (p.run < p.taxi && p.speed > TAXI) p.speed = TAXI; }
        else p.speed += SLOW * SLOW / (2 * RUN) * DT;
        if (p.road) { if (p.speed > 0) { float at[2], way[2] = {p.hx, p.hy}; p.run += p.speed * DT; p.side *= 0.95f; Smooth(p.trail, p.run, p.full, at, way); Steer(p, way); x = at[0] - way[1] * p.side; y = at[1] + way[0] * p.side; } if (p.speed >= SLOW || p.run > p.full - 2500) { p.road = p.base = false; To(p, o, CLIMB); } Wheels(p, o, x, y); return; }
        x += p.hx * p.speed * DT; y += p.hy * p.speed * DT; if (p.speed >= SLOW) To(p, o, CLIMB); Wheels(p, o, x, y); return;
    }
    if (p.mode == CLIMB) { p.bank *= 0.8f; Fly(p, o, cruise, At(o, 0x17c) + 9000, true, 0.2f); if (At(o, 0x17c) - Ground(At(o, 0x174), At(o, 0x178)) > gear + 4000) To(p, o, FLY); return; }
    if (p.mode == ROLLOUT) {
        if ((!land || Abs(end[0] - p.ex) > 3000 || Abs(end[1] - p.ey) > 3000) && Allowed(p.unit)) { p.dx = p.hx; p.dy = p.hy; p.road = p.base = false; To(p, o, ROLL); Wheels(p, o, x, y); return; } // new order: take off again
        Show(p, o);
        if (p.road) { // along the road
            float at[2], way[2] = {p.hx, p.hy}, rest = p.full - p.run; p.side *= 0.92f; p.speed = Clamp(Root(2 * p.brake * rest), 500, p.speed); p.run += p.speed * DT; rest = p.full - p.run; if (rest <= 60) { p.run = p.full; p.speed = p.side = 0; if (t) t->done = 1; if (early) p.hold = 40; To(p, o, GROUND); }
            Smooth(p.trail, p.run, p.full, at, way); Steer(p, way); Wheels(p, o, at[0] - way[1] * p.side, at[1] + way[0] * p.side); return;
        }
        float left = (p.tx - x) * p.dx + (p.ty - y) * p.dy; p.side *= 0.92f; p.speed = Clamp(Root(2 * p.brake * left), 500, p.speed); left -= p.speed * DT;
        if (left <= 60) { p.speed = 0; p.side = left = 0; if (t) t->done = 1; if (early) p.hold = 40; To(p, o, GROUND); }
        Wheels(p, o, p.tx - p.dx * left - p.dy * p.side, p.ty - p.dy * left + p.dx * p.side); return;
    }
    if (land) {
        float mx = end[0] - p.ex, my = end[1] - p.ey;
        if (p.mode == FLY || mx * mx + my * my > 9000000.0f) {
            p.tx = p.ex = end[0]; p.ty = p.ey = end[1]; mx = p.gx - end[0]; my = p.gy - end[1];
            if (p.goal && mx * mx + my * my < 40000.0f * 40000.0f && FreeGround(o, p.gx, p.gy)) { p.tx = p.gx; p.ty = p.gy; } else if (!p.goal && !early) p.chosen = false; // the game wants to land where the plane is now; take the place the player clicked just before
            p.goal = false; p.tries = 0; if (p.chosen) { p.dx = p.vx; p.dy = p.vy; } else PickLanding(p, o, x, y);
            { float wx = p.tx - x, wy = p.ty - y, wl = Root(wx * wx + wy * wy); if (p.chosen) { wx = p.vx; wy = p.vy; } else if (wl > 130000) { wx /= wl; wy /= wl; } else { wx = p.hx; wy = p.hy; } p.road = RoadLanding(o, p.tx, p.ty, wx, wy, p.chosen, p.trail); if (p.road) Align(p); } To(p, o, CIRCUIT); float off = (y - p.ty) * p.dx - (x - p.tx) * p.dy; Side(p, off); }
        Show(p, o); float along = (x - p.tx) * p.dx + (y - p.ty) * p.dy, off = (y - p.ty) * p.dx - (x - p.tx) * p.dy, left = -STOP_RUN - along, head = p.hx * p.dx + p.hy * p.dy, rate = p.tries > 2 ? 2 * TURN : TURN; p.circling = false;
        const float r = SLOW * DT / rate; float base = Ground(p.tx, p.ty);
        if (p.mode == CIRCUIT && At(o, 0x17c) - Ground(x, y) > g_height + 12000 && along > -STOP_RUN - FINAL - 5 * At(o, 0x17c)) { // still at the normal height of a plane and too close for a straight descent: spiral down
            Steer(p, o, -p.hy * p.side, p.hx * p.side, false, TURN); Fly(p, o, SLOW + 2000, 0, false, 0.25f); return;
        }
        if (p.mode == CIRCUIT) {
            if (++p.step > 700) { p.step = 0; p.tries += 3; p.dx = -p.dx; p.dy = -p.dy; if (p.road) { for (int i = 0, j = p.trail.n - 1; i < j; ++i, --j) for (int k = 0; k < 2; ++k) { const float v = p.trail.p[i][k]; p.trail.p[i][k] = p.trail.p[j][k]; p.trail.p[j][k] = v; } Align(p); } Side(p, -off); return Fly(p, o, SLOW, 0, false, 0.25f); } // stuck in a corner of the map: try from the other side
            const bool straight = along < -STOP_RUN - 70000 && (head > 0 || left > 150000); // comes from the right side already
            float ta = straight ? Clamp(along + (left > 180000 ? 0.5f * left : 90000.0f), -1e9f, -STOP_RUN) : -STOP_RUN - FINAL, gate = -STOP_RUN - FINAL - along, slant = Root(gate * gate + off * off), to = straight || gate > CUT * slant ? 0 : 2.1f * r * p.side, da = ta - along, dof = to - off;
            if ((head > 0.8f && Abs(off) < 25000 && left > 60000 && left < 150000) || (!straight && da * da + dof * dof < 20000.0f * 20000.0f) || (!straight && head < 0 && along < ta && Abs(dof) < 40000)) To(p, o, APPROACH);
            else { Steer(p, o, da * p.dx - dof * p.dy, da * p.dy + dof * p.dx, !straight, rate); Fly(p, o, (straight ? left > 170000 : da * da + dof * dof > 130000.0f * 130000.0f) ? cruise : SLOW + 2000, 0, false, 0.25f); return; }
        }
        // Approach: follow the centre line down to the touch-down point.
        float look = head > 0 ? 38000.0f : 5000.0f; Steer(p, o, look * p.dx + off * p.dy, look * p.dy - off * p.dx, false, rate);
        if (++p.step > 5 && left < 9000 && (Abs(off) > 3500 || head < 0.94f || left < -30000)) { ++p.tries; Side(p, off); To(p, o, CIRCUIT); Say(p, o, "goes around"); Fly(p, o, cruise, 0, false, 0.25f); return; }
        float high = Clamp(left, 0, 1e9f) * FINAL_SLOPE, top = g_height; if (left < 12000) high *= 0.5f + left / 24000; // flare
        if (high > top || head < 0.7f) { Fly(p, o, SLOW, 0, false, 0.25f); return; }
        if (left < 10000) base = Ground(x + p.hx * 3000, y + p.hy * 3000); // the strip may lie lower or higher than its end
        Fly(p, o, SLOW, base + gear + high, true, 0.2f); x = At(o, 0x174); y = At(o, 0x178);
        if (left < 9000 && At(o, 0x17c) - Ground(x, y) < gear + 150) {
            p.side = (y - p.ty) * p.dx - (x - p.tx) * p.dy; float run = (p.tx - x) * p.dx + (p.ty - y) * p.dy; if (p.road) { p.run = Clamp(STOP_RUN - run, 0, p.full * 0.5f); run = p.full - p.run; } if (run < 8000) run = 8000;
            p.hx = p.dx; p.hy = p.dy; p.brake = p.speed * p.speed / (2 * run); To(p, o, ROLLOUT);
        }
        return;
    }
    if (p.mode != FLY) To(p, o, FLY);
    if (goal && state == 11 && t->speed == 0) { // the altitude button: "stay here at another height". Our planes have only the normal height of a plane.
        p.high = true; t->done = 1; Say(p, o, "altitude: stays high"); Steer(p, o, p.hx, p.hy, false, TURN); Fly(p, o, cruise, 0, false, 0.25f); return;
    }
    if (goal && state == 11) {
        const Course* c = Find(end[0], end[1]); const bool other = p.nx != end[0] || p.ny != end[1];
        if (other || (c && c->stamp > p.stamp)) { // new target: how would the plane land there? Worked out on every computer, shown only to the player who asked.
            Plane q = p; float lx = end[0] - x, ly = end[1] - y, l = Root(lx * lx + ly * ly); if (l > 1) { q.hx = lx / l; q.hy = ly / l; } q.tx = p.nx = end[0]; q.ty = p.ny = end[1]; PickLanding(q, o, end[0] - q.hx * REACHED, end[1] - q.hy * REACHED); p.vx = q.dx; p.vy = q.dy;
            p.chosen = c && (c->dx || c->dy); p.stamp = g_stamp; p.landing = c && !c->drop && *(int*)(*(DWORD*)CLOCK + 0xd0) - c->at < 150; p.drop = c && c->drop; p.jumping = false; if (p.chosen) { p.vx = c->dx; p.vy = c->dy; Say(p, o, "direction chosen by the player"); }
        }
        if (p.drop) { // paradrop: low and slowly over the place
            const float wx = end[0] - x, wy = end[1] - y; t->done = 0; p.circling = p.goal = false; if (Jump_(p, x, y, At(o, 0x17c), end)) { Steer(p, o, p.hx, p.hy, false, TURN); Fly(p, o, SLOW, 0, false, 0.25f); return; }
            if (p.jumping || !CanJump(p.unit)) { p.drop = p.jumping = false; t->done = 1; Steer(p, o, p.hx, p.hy, false, TURN); Fly(p, o, cruise, 0, false, 0.25f); return; } // all out: stay around here
            Steer(p, o, wx, wy, true, TURN); Fly(p, o, wx * wx + wy * wy < RUN_IN * RUN_IN ? SLOW : cruise, 0, false, 0.25f); return;
        }
        Preview(p, o, end[0], end[1]); float wx = end[0] - x, wy = end[1] - y; p.circling = false; if (wx * wx + wy * wy < REACHED * REACHED) { t->done = 1; p.gx = end[0]; p.gy = end[1]; p.goal = true; } else { t->done = 0; p.goal = false; }
        Steer(p, o, wx, wy, true, TURN); Fly(p, o, cruise, 0, false, 0.25f); return;
    }
    if (!p.circling) { p.circling = true; p.ax = x; p.ay = y; Say(p, o, "circles"); } // nothing to do: circle around this place
    float rx = x - p.ax, ry = y - p.ay, n = Root(rx * rx + ry * ry), pull; if (n < 1) { rx = p.hy; ry = -p.hx; n = 1; } rx /= n; ry /= n; pull = Clamp((ORBIT - n) / 30000, -1, 1);
    if (n < ORBIT * 0.5f) Steer(p, o, p.hx, p.hy, false, TURN); else Steer(p, o, -ry + rx * pull, rx + ry * pull, false, TURN);
    Fly(p, o, SLOW + 3000, 0, false, 0.25f);
}

// Where does this plane fly? For the lines on the map; it only reads. Without "way": 0 not our plane, 1 no way to show, otherwise a sign that changes with the plan, and the end of the way.
// With "way": the places, five per second of flight, worked out with the same turns that the plane makes.
static DWORD Way(DWORD unit, float* end, float (*way)[2], int most) {
    const Plane* f = nullptr; for (const auto& q : P) if (q.o && q.unit == unit) f = &q; if (!f) return 0; Plane q = *f; float x = At(q.o, 0x174), y = At(q.o, 0x178); const bool land = q.mode == CIRCUIT || q.mode == APPROACH;
    if (land) { const float last = -STOP_RUN - 60000; end[0] = q.tx + last * q.dx; end[1] = q.ty + last * q.dy; if ((x - q.tx) * q.dx + (y - q.ty) * q.dy > last && q.mode == APPROACH) return way ? 0 : 1; } // from there on the landing arrows show it
    else if ((q.mode == FLY || q.mode == CLIMB || q.mode == ROLL) && !q.circling && q.nx > -4e6f) { end[0] = q.nx; end[1] = q.ny; if ((q.nx - x) * (q.nx - x) + (q.ny - y) * (q.ny - y) < REACHED * REACHED) return way ? 0 : 1; } else return way ? 0 : 1;
    if (!way) { DWORD h = land ? 77 : 33; const float v[5] = {end[0], end[1], land ? q.dx : 0, land ? q.dy : 0, land ? q.side : 0}; for (float w : v) { DWORD b; memcpy(&b, &w, 4); h = (h ^ b) * 16777619u; } return h | 2; }
    int n = 0; for (int i = 0; i < 2000 && n < most; ++i) {
        if (land) {
            const float along = (x - q.tx) * q.dx + (y - q.ty) * q.dy, off = (y - q.ty) * q.dx - (x - q.tx) * q.dy, left = -STOP_RUN - along, head = q.hx * q.dx + q.hy * q.dy, rate = q.tries > 2 ? 2 * TURN : TURN, r = SLOW * DT / rate; if (q.mode == APPROACH && left <= 60000) break;
            if (q.mode == CIRCUIT) {
                const bool straight = along < -STOP_RUN - 70000 && (head > 0 || left > 150000); const float ta = straight ? Clamp(along + (left > 180000 ? 0.5f * left : 90000.0f), -1e9f, -STOP_RUN) : -STOP_RUN - FINAL, gate = -STOP_RUN - FINAL - along, slant = Root(gate * gate + off * off), to = straight || gate > CUT * slant ? 0 : 2.1f * r * q.side, da = ta - along, dof = to - off;
                if ((head > 0.8f && Abs(off) < 25000 && left > 60000 && left < 150000) || (!straight && da * da + dof * dof < 20000.0f * 20000.0f) || (!straight && head < 0 && along < ta && Abs(dof) < 40000)) q.mode = APPROACH; else Steer(q, q.o, da * q.dx - dof * q.dy, da * q.dy + dof * q.dx, !straight, rate);
            }
            if (q.mode == APPROACH) { const float look = head > 0 ? 38000.0f : 5000.0f; Steer(q, q.o, look * q.dx + off * q.dy, look * q.dy - off * q.dx, false, rate); if (i > 5 && left < 60000 && head < 0.5f) break; }
        } else { const float wx = end[0] - x, wy = end[1] - y; if (wx * wx + wy * wy < REACHED * REACHED) break; Steer(q, q.o, wx, wy, true, TURN); }
        const float v = q.speed < SLOW ? SLOW : q.speed; x += q.hx * v * DT; y += q.hy * v * DT; if (i % 5 == 4) { way[n][0] = x; way[n++][1] = y; }
    }
    return (DWORD)n;
}
static DWORD InterfaceId(DWORD id) { DWORD e = ((DWORD (__fastcall*)(DWORD*, void*))0xb006d0u)(&id, nullptr); return e ? *(DWORD*)(e + 0x1c) : 0; }
// Places the local player clicked for unloading; only for the arrows.
static struct Wish { DWORD id; float x, y; } g_wish[16]; static int g_next;
static bool Wished(DWORD unit, float x, float y) {
    if (!g_arrows) return false; DWORD id = 0; bool r = false; EnterCriticalSection(&g_lock);
    for (auto& w : g_wish) if (w.id) { if (!id) id = InterfaceId(unit); if (w.id == id && Abs(w.x - x) < 60000 && Abs(w.y - y) < 60000) r = true; } LeaveCriticalSection(&g_lock); return r;
}
static void Preview(const Plane& p, DWORD o, float x, float y) { Plane q = p; q.tx = x; q.ty = y; q.dx = p.vx; q.dy = p.vy; if (Wished(p.unit, x, y)) Show(q, o); }

// --- "Unload", then click a place. For our flying planes the Unload button starts "choose a place": the player clicks a
// place. That click sends two normal orders: move there, then (queued) unload. Both travel like all other orders, so every
// computer of a multiplayer game gets them. A plane on the ground still unloads at once.
static volatile bool g_can[64]; // something inside can jump
static const DWORD MOVE = 3, UNLOAD = 5, LAND = 9; static volatile LONG g_armed; static volatile DWORD g_air[64], g_group[64]; static volatile bool g_buttons; // g_air: interface ids of our planes in the air
static void Publish(DWORD o, bool air) { // simulation thread; writes only g_air
    static struct { DWORD unit, id; int seen; } L[64]; int now = *(int*)(*(DWORD*)CLOCK + 0xd0); DWORD unit = *(DWORD*)(o + 8); int k = -1;
    for (int i = 0; i < 64; ++i) { if (L[i].unit == unit && L[i].seen) k = i; else if (L[i].seen && (now < L[i].seen || now - L[i].seen > 60)) { L[i].seen = 0; g_air[i] = 0; g_group[i] = 0; } }
    if (k < 0) for (int i = 0; i < 64 && k < 0; ++i) if (!L[i].seen) { k = i; L[i].unit = unit; L[i].id = 0; } if (k < 0) return;
    L[k].seen = now ? now : 1;
    if (!L[k].id || now % 25 == 0) { // find the interface id of the company this plane belongs to
        L[k].id = 0; DWORD kinds = *(DWORD*)0x201e6a0u, box = kinds ? *(DWORD*)(0x2026f10u + 4 * *(DWORD*)(kinds + 0x1f8)) : 0, ids = *(DWORD*)(*(DWORD*)CLOCK + 0x54); struct { DWORD* at; DWORD count; } all = {};
        if (box && ids) {
            ((void (__fastcall*)(DWORD, void*, void*, DWORD))*(DWORD*)(*(DWORD*)box + 0x3c))(box, nullptr, &all, 0); DWORD n = *(DWORD*)(ids + 4) & 0x7ffffff; const DWORD* e = *(const DWORD**)(ids + 8);
            for (DWORD i = 0; i < n && e && all.at && !L[k].id; ++i, e += 2) {
                DWORD c = e[1] ? *(DWORD*)(e[1] + 0x20) : ~0u, company = c != ~0u && (c & 0xffff) < all.count ? all.at[c & 0xffff] : 0; if (!company) continue;
                const DWORD* u = *(const DWORD**)(company + 0x30); for (DWORD j = 0, m = *(DWORD*)(company + 0x34); u && j < m && j < 32; ++j) if (u[j] == unit) L[k].id = e[0];
            }
        }
    }
    // The player selects single planes, so their own id matters most; the company's id is accepted too.
    if (now % 5 == 0) g_can[k] = CanJump(unit); g_group[k] = air ? L[k].id : 0; g_air[k] = air ? InterfaceId(unit) : 0;
}
struct Ids { DWORD a, b; const DWORD* at; DWORD count; }; // the game's list of selected companies
static bool AllInAir(const Ids* l) {
    if (!l || !l->at || !l->count || l->count > 64) return false;
    for (DWORD i = 0; i < l->count; ++i) { bool found = false; for (int k = 0; k < 64; ++k) if (l->at[i] && (g_air[k] == l->at[i] || g_group[k] == l->at[i])) found = true; if (!found) return false; } return true;
}
static bool AllJump(const Ids* l) { if (!AllInAir(l)) return false; for (DWORD i = 0; i < l->count; ++i) { bool can = false; for (int k = 0; k < 64; ++k) if (g_can[k] && l->at[i] && (g_air[k] == l->at[i] || g_group[k] == l->at[i])) can = true; if (!can) return false; } return true; }
static void Refused(const Ids* l) { if (++g_said <= 3000) Log("unload: at once, %d selected, first %08x, planes in the air %08x %08x\r\n", l ? l->count : 0, l && l->at && l->count ? l->at[0] : 0, g_air[0], g_group[0]); }
typedef void (__fastcall *PressFn)(DWORD panel, void* edx, DWORD button); static const DWORD PRESS_FN = 0x12090d0u, CLICK_FN = 0x1209430u, GIVE_FN = 0xbd77a0u;
static void Let();
static void __fastcall Press(DWORD panel, void* edx, DWORD button) { // interface thread: an order button or its key
    if (const DWORD type = button ? *(DWORD*)(button + 0x30) : 0; type == UNLOAD || type == LAND) { // both work the same way: only the last order differs
        DWORD view = *(DWORD*)(panel + 0x10), selection = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr); const Ids* l = selection ? ((const Ids* (__fastcall*)(DWORD, void*))0x1318dc0u)(selection, nullptr) : nullptr;
        // Not through the Move button: the game refuses that button for helicopters. Start "choose a place" directly.
        if (AllInAir(l)) {
            Let(); g_armed = (LONG)type; if (++g_said <= 3000) Log("%s: choose a place\r\n", type == LAND ? "land" : "unload"); DWORD manager = ((DWORD (__fastcall*)(DWORD, void*))0x51a500u)(view, nullptr);
            ((void (__fastcall*)(DWORD, void*, DWORD))0x1358d50u)(manager, edx, MOVE); return;
        } else if (type == UNLOAD) Refused(l);
    }
    g_armed = 0; RouteDrop(); ((PressFn)PRESS_FN)(panel, edx, button);
}
static void __fastcall Picture(DWORD manager, void* edx, DWORD type) { // interface thread: a click on the picture of the cargo
    DWORD selection = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(*(DWORD*)(manager + 8), nullptr); const Ids* l = selection ? ((const Ids* (__fastcall*)(DWORD, void*))0x1318dc0u)(selection, nullptr) : nullptr;
    LONG arm = type == UNLOAD && AllInAir(l) ? (LONG)UNLOAD : 0; Let(); g_armed = arm; if (arm) { type = MOVE; if (++g_said <= 3000) Log("unload: choose a place (picture)\r\n"); } else Refused(l);
    ((void (__fastcall*)(DWORD, void*, DWORD))0x1358d50u)(manager, edx, type);
}
// Press, pull, release: the plane stops where the button went down and lands in the direction of the pull.
static const DWORD MOUSE_SLOT = 0x1a02d14u, MOUSE_FN = 0x12078c0u, EXEC_CALL = 0xb2bf20u, EXEC_FN = 0xb30fd0u; static const float MARK = 3e7f, JUMP = 9e7f, SPAN = 1e6f; // JUMP: the same for a paradrop
static float g_way[16][2]; static DWORD g_last_order[16]; static LONG g_in, g_out; // directions on their way from the interface to the simulation
static bool Spot(DWORD policy, DWORD ev, float* at) { // the ground under the mouse
    struct alignas(16) { BYTE ok, a[15]; float at[4]; BYTE b[64]; } hit = {}; ((void (__fastcall*)(DWORD, void*, void*, DWORD))0x998300u)(*(DWORD*)(policy + 0x14), nullptr, &hit, ev);
    at[0] = hit.at[0]; at[1] = hit.at[1]; return hit.ok && Abs(at[0]) < 1e7f && Abs(at[1]) < 1e7f;
}
static void Let() { if (g_arrows) { EnterCriticalSection(&g_lock); g_drag.on = g_drag.held = false; LeaveCriticalSection(&g_lock); } }
static bool Pull(float x, float y) { float dx = x - g_drag.x, dy = y - g_drag.y, l = Root(dx * dx + dy * dy); if (l < PULL) return false; g_drag.dx = dx / l; g_drag.dy = dy / l; return true; }
static void __fastcall Mouse(DWORD policy, void* edx, DWORD ev) { // interface thread, only while the game waits for a place
    float to[3]; if (!g_armed) if (const int used = RouteMouse(policy, ev, to)) { *(BYTE*)(ev + 0x33) = 1; *(DWORD*)(ev + 0x34) = 0; if (used == 2) ((void (__fastcall*)(DWORD, void*, const float*, DWORD))CLICK_FN)(policy, edx, to, 0); return; }
    if (g_arrows && g_armed && !*(BYTE*)(ev + 0x33) && !*(DWORD*)(ev + 0x34)) {
        const DWORD left = *(DWORD*)(ev + 0x38); float at[2];
        if (*(DWORD*)(ev + 0x3c) == 2) { g_armed = 0; Let(); } // cancelled
        else if (left != 2 && (left == 1 || g_drag.held) && Spot(policy, ev, at)) {
            EnterCriticalSection(&g_lock); if (!g_drag.held) { g_drag.held = true; g_drag.on = false; g_drag.x = at[0]; g_drag.y = at[1]; } else g_drag.on = Pull(at[0], at[1]); LeaveCriticalSection(&g_lock);
        }
    }
    ((void (__fastcall*)(DWORD, void*, DWORD))MOUSE_FN)(policy, edx, ev);
}
static void __fastcall Click(DWORD policy, void* edx, const float* at, DWORD queue) { // interface thread: the click on the map
    float to[3] = {at[0], at[1], at[2]}; if (!g_armed) if (const int used = RouteClick(policy, at, queue, to)) { if (used == 2) ((void (__fastcall*)(DWORD, void*, const float*, DWORD))CLICK_FN)(policy, edx, to, 0); return; }
    if (const LONG what = InterlockedExchange(&g_armed, 0)) {
        g_last_order[g_in & 15] = (DWORD)what; float* w = g_way[g_in & 15]; w[0] = w[1] = 0; if (g_arrows) { EnterCriticalSection(&g_lock); if (g_drag.held && Abs(at[0]) < 1e7f && Abs(at[1]) < 1e7f && Pull(at[0], at[1])) { w[0] = g_drag.dx; w[1] = g_drag.dy; to[0] = g_drag.x; to[1] = g_drag.y; } LeaveCriticalSection(&g_lock); }
        if (++g_said <= 3000) Log(w[0] || w[1] ? "unload: place and direction chosen\r\n" : "unload: place clicked\r\n"); InterlockedIncrement(&g_in);
    }
    Let(); ((void (__fastcall*)(DWORD, void*, const float*, DWORD))CLICK_FN)(policy, edx, to, queue);
}
static DWORD __cdecl Give(DWORD type, DWORD a, DWORD b, DWORD companies, DWORD targets, DWORD queue) { // simulation thread: the click arrives
    const bool unload = type == MOVE && g_out != g_in, jump = unload && g_last_order[g_out & 15] != LAND && AllJump((const Ids*)companies); float second[2]; // every order has a second point (for lines of units). It carries the direction here; Exec takes it out again.
    if (unload) { const float* w = g_way[g_out & 15]; const float mark = jump ? JUMP : MARK; second[0] = mark + w[0] * SPAN; second[1] = mark + w[1] * SPAN; b = (DWORD)second; type = 0x20; } // 0x20: the same order as a plain right click, which helicopters accept
    DWORD r = ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD))GIVE_FN)(type, a, b, companies, targets, queue);
    if (jump) { InterlockedIncrement(&g_out); if (++g_said <= 3000) Log("drop: fly there and jump\r\n"); } // no order to land behind it
    else if (unload) { const DWORD what = g_last_order[g_out & 15] == LAND ? LAND : UNLOAD; InterlockedIncrement(&g_out); ((void (__cdecl*)(DWORD, DWORD, DWORD))0xcfe1d0u)(what, companies, 1); if (++g_said <= 3000) Log(what == LAND ? "land: fly there and land\r\n" : "unload: fly there and unload\r\n");
        const Ids* l = (const Ids*)companies; const float* at = (const float*)a; if (g_arrows && l && l->at && at) { EnterCriticalSection(&g_lock); for (DWORD i = 0; i < l->count && i < 16; ++i) { for (auto& w : g_wish) if (w.id == l->at[i]) w.id = 0; g_wish[g_next++ & 15] = {l->at[i], at[0], at[1]}; } LeaveCriticalSection(&g_lock); }
    }
    return r;
}
static bool g_place; // the order that is being carried out is "Unload" or "Land" and a place
static void Ordered(const DWORD* at, DWORD count, const float* a) { // which of our planes does this order reach? at: numbers of units or of their companies
    if (!at || !count || count > 512) return; for (const auto& p : P) if (p.o) { const DWORD m = CompanyModule(p.unit), group = m ? *(DWORD*)(m + 0x10) : ~0u; for (DWORD i = 0; i < count; ++i) if (at[i] == p.unit || (group != ~0u && at[i] == group)) { Called(p.unit, a[0], a[1], g_place); if (++g_said <= 3000) Log("CARGO unit %08x gets an order for %d,%d%s\r\n", p.unit, (int)a[0], (int)a[1], g_place ? ", place to land" : ""); break; } }
}
static void NewBattle(); static void __fastcall Exec(DWORD item, void* edx, DWORD units, DWORD targets, const float* a, const float* b, DWORD c, DWORD d, DWORD e) { // simulation thread of every computer: the order is carried out
    NewBattle(); float plain[2]; const bool jump = b[0] > JUMP - 3 * SPAN && b[0] < JUMP + 3 * SPAN && b[1] > JUMP - 3 * SPAN && b[1] < JUMP + 3 * SPAN, place = jump || (b[0] > MARK / 2 && b[0] < 2 * MARK && b[1] > MARK / 2 && b[1] < 2 * MARK); g_place = place;
    if (place) {
        const float mark = jump ? JUMP : MARK; float dx = (b[0] - mark) / SPAN, dy = (b[1] - mark) / SPAN, l = Root(dx * dx + dy * dy); if (l > 0.5f) { dx /= l; dy /= l; } else dx = dy = 0;
        ++g_stamp; g_course[g_stamp & 63] = {g_stamp, *(int*)(*(DWORD*)CLOCK + 0xd0), a[0], a[1], dx, dy, jump}; plain[0] = a[0]; plain[1] = a[1]; b = plain;
    }
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, const float*, const float*, DWORD, DWORD, DWORD))EXEC_FN)(item, edx, units, targets, a, b, c, d, e); g_place = false;
}
// Is a button of the order panel there, and may it be pressed? The game says no to "Unload" for a plane without units in it; one with supplies has something to unload, too.
static const DWORD OFFER_SLOT = 0x1a142b4u, OFFER_FN = 0x1357bf0u; static void __fastcall Offer(DWORD manager, void* edx, DWORD type, const DWORD* at, DWORD count, BYTE* flags) {
    ((void (__fastcall*)(DWORD, void*, DWORD, const DWORD*, DWORD, BYTE*))OFFER_FN)(manager, edx, type, at, count, flags); if (type != UNLOAD || !flags || (flags[0] && flags[1])) return; const Ids l = {0, 0, at, count}; if (AllJump(&l)) flags[0] = flags[1] = 1;
}
static void Buttons() {
    static const struct { DWORD at, was; void* now; } C[6] = {{EXEC_CALL, EXEC_FN, (void*)&Exec}, {0x11dcc5du, 0x1358d50u, (void*)&Picture}, {0x120921eu, PRESS_FN, (void*)&Press}, {0x1203f0cu, PRESS_FN, (void*)&Press}, {0x120795au, CLICK_FN, (void*)&Click}, {0x1209248u, GIVE_FN, (void*)&Give}};
    for (auto& c : C) { BYTE b[5]; if (!Rd(c.at, b, 5) || b[0] != 0xe8 || *(DWORD*)(b + 1) != c.was - (c.at + 5)) { Log("unload button off: unexpected game version\r\n"); return; } }
    DWORD slot = 0, was; if (!Rd(MOUSE_SLOT, &slot, 4) || slot != MOUSE_FN || !VirtualProtect((void*)MOUSE_SLOT, 4, PAGE_READWRITE, &was)) { Log("unload button off: unexpected game version\r\n"); return; }
    *(DWORD*)MOUSE_SLOT = (DWORD)&Mouse; VirtualProtect((void*)MOUSE_SLOT, 4, was, &was);
    for (auto& c : C) { DWORD old; if (!VirtualProtect((void*)c.at, 5, PAGE_EXECUTE_READWRITE, &old)) return; *(DWORD*)(c.at + 1) = (DWORD)c.now - (c.at + 5); VirtualProtect((void*)c.at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)c.at, 5); }
    Swap(OFFER_SLOT, OFFER_FN, (void*)&Offer, "unload button for supplies"); g_buttons = true; Log("unload button on\r\n");
}

static bool Mine(int state) { return state == 3 || state == 6 || state == 7 || state == 8 || state == 10 || state == 11; } // in the air and in control
static struct { DWORD unit; int at; } g_met[4096]; // when a plane with this unit number was last moved. Only numbers: an address differs from computer to computer and may not decide anything
static void NewBattle(); static Plane* Get(DWORD o, bool& fresh) {
    int now = *(int*)(*(DWORD*)CLOCK + 0xd0); DWORD unit = *(DWORD*)(o + 8); Plane* spare = &P[0]; fresh = false;
    NewBattle(); // nothing from the armory or an earlier battle may remain, or two computers could differ
    auto& met = g_met[unit & 4095]; const bool known = met.at && met.unit == unit && now + 1 - met.at <= 50; met = {unit, now + 1};
    for (auto& p : P) { if (p.o == o && p.unit == unit && now >= p.seen && now - p.seen < 20 && Abs(At(o, 0x174) - p.at[0]) + Abs(At(o, 0x178) - p.at[1]) + Abs(At(o, 0x17c) - p.at[2]) < 3000) { p.seen = now; return &p; } if (p.o == o) p.o = 0; }
    for (auto& p : P) if (!p.o || p.seen > now || now - p.seen > 100) { spare = &p; break; }
    memset(spare, 0, sizeof *spare); spare->o = o; spare->unit = unit; spare->seen = now; fresh = true;
    spare->fresh = !known; spare->high = true; spare->born = now; spare->before.step = -1; return spare; // fresh: it has just come into the battle
}
typedef void (__fastcall *StepFn)(DWORD o, void* edx);
static DWORD g_step; // the movement step without our planes: the game's function, or the one the extension put in its place
static void One(DWORD o, void* edx, Plane& p, bool fresh) {
    int& state = *(int*)(o + 0x160); float x = At(o, 0x174), y = At(o, 0x178), z = At(o, 0x17c);
    if (g_wheels > 0) At(o, 0x1c4) = g_wheels; // the game has a place for the height of the wheels but never fills it
    if (fresh) {
        const float* q = (const float*)(o + 0x1a0); float hx = 1 - 2 * (q[2] * q[2] + q[3] * q[3]), hy = 2 * (q[1] * q[2] + q[0] * q[3]), n = Root(hx * hx + hy * hy); if (n > 0.01f) { p.hx = hx / n; p.hy = hy / n; } else p.hx = 1;
        bool down = !Mine(state) || z - Ground(x, y) < At(o, 0x1c4) + 300; p.mode = down ? GROUND : FLY; p.speed = down ? 0 : SLOW; Say(p, o, "new"); if (g_said <= 500) Log("  state %d wheels %d\r\n", state, (int)At(o, 0x1c4));
    }
    Runways();
    if (p.fresh && *(int*)(*(DWORD*)CLOCK + 0xd0) > 0 && p.before.fresh) { // one in each step, the one with the lowest number in the network first: each takes the first place that is free
        bool first = true; for (const auto& q : P) if (Here(q) && Real(q) && &q != &p && q.name < p.name && Was(q).fresh) first = false; if (first) { p.fresh = false; AtBase(p, o); }
    } // not while the players still place their units
    if (!Mine(state)) { // on the ground, starting its engines, or shot down: the game's own code
        if (state == 2 || state == 9) { p.mode = GROUND; p.speed = 0; } p.may = false; /* it does something else now: nobody has to wait for it */
        ((StepFn)g_step)(o, edx); if (state == 2 && Abs(At(o, 0x17c) - Ground(x, y) - At(o, 0x1c4)) > 40) Wheels(p, o, At(o, 0x174), At(o, 0x178)); if (Mine(state) && p.mode == GROUND) { At(o, 0x174) = x; At(o, 0x178) = y; At(o, 0x17c) = z; } return;
    }
    // The altitude order leaves the unit at level 3, "just above the ground". Our plane is not there: put it back to 4, "flying".
    DWORD unit = ((DWORD (__cdecl*)(DWORD))UNIT_FN)(o + 8); *(DWORD*)(o + 0x2e0) = 0; const DWORD* flags = ((const DWORD* (__cdecl*)(DWORD))0xa94230u)(o + 8); if (unit && flags && (flags[3] & 8) && !*(DWORD*)(o + 0x1bc)) ((void (__cdecl*)(DWORD))0xba0130u)(o + 8);
    int before = state; ((void (__fastcall*)(DWORD, void*))STATE_FN)(o, nullptr); // the same three steps as the game's function
    if (((float (__cdecl*)())TIME_FN)() > At(o, 0x1dc)) ((void (__fastcall*)(DWORD, void*))*(DWORD*)(*(DWORD*)o + 0xd8))(o, nullptr);
    if (!Mine(state)) { if (g_said < 500) Log("CARGO %08x leaves control: state %d to %d\r\n", o, before, state); return; }
    *(BYTE*)(o + 0x278) = 0; float cruise = Clamp(At(o, 0x280), 15000, 30000); Move(p, o, state, *(Target**)(o + 0x1bc), cruise);
}
static void __fastcall Step(DWORD o, void* edx) {
    if (!IsCargo(o)) { ((StepFn)g_step)(o, edx); return; }
    bool fresh; Plane& p = *Get(o, fresh); p.name = NetName(p.unit); p.before = Now_(p); One(o, edx, p, fresh);
    const bool air = Mine(*(int*)(o + 0x160)) && p.mode != GROUND && At(o, 0x17c) - Ground(At(o, 0x174), At(o, 0x178)) > At(o, 0x1c4) + 600; // a flying plane is a plane for all weapons, on the ground it is what the game says
    if (air != p.air) { p.air = air; const DWORD place = ((DWORD (__cdecl*)(DWORD))UNIT_FN)(o + 8); const int kind = air ? 5 : ((int (__cdecl*)(DWORD))0xb9d2c0u)(o + 8); if (place) ((void (__fastcall*)(DWORD, void*, const int*))0xb53a90u)(place, nullptr, &kind); if (g_said <= 500) Log("CARGO %08x %s\r\n", o, air ? "is a target for plane weapons" : "is a target as before"); }
    if (g_buttons) Publish(o, Mine(*(int*)(o + 0x160)) && p.mode != GROUND); for (int i = 0; i < 3; ++i) p.at[i] = At(o, 0x174 + 4 * i); // a new unit in the same memory is somewhere else
}

// --- The armory and the deck. The game never accepts a unit with a Transporter module as a card of its own, only as the
// ride of another unit. Five calls ask for that module. For our planes (logistics tab, carries infantry and vehicles) the
// answer is "none" there. Everywhere else, and for all other units, nothing changes.
typedef DWORD (__fastcall *ModuleFn)(DWORD unit, void* edx, const DWORD* kind);
static const DWORD MODULE_FN = 0xafc450u, HAS_FN = 0xafd2a0u; static bool g_card;
static bool OwnCard(DWORD unit, const DWORD* kind) {
    if (*(DWORD*)(unit + 0xa8) != 3) return false; DWORD t = ((ModuleFn)MODULE_FN)(unit, nullptr, kind); // TTransporterModuleDescriptor: categories at 0x20, count at 0x24
    if (!t || *(DWORD*)(t + 0x24) < 2) return false;
    if (!g_card) { g_card = true; Log("cargo planes can be used as cards\r\n"); } return true;
}
static DWORD __fastcall Module(DWORD unit, void* edx, const DWORD* kind) { return OwnCard(unit, kind) ? 0 : ((ModuleFn)MODULE_FN)(unit, edx, kind); }
static DWORD __fastcall Has(DWORD unit, void* edx, const DWORD* kind) { return OwnCard(unit, kind) ? 0 : ((ModuleFn)HAS_FN)(unit, edx, kind); }
static bool Cards() {
    static const struct { DWORD at, was; void* now; } C[5] = {{0xbebb0bu, MODULE_FN, (void*)&Module}, {0xbefb48u, MODULE_FN, (void*)&Module}, {0xbe95eeu, HAS_FN, (void*)&Has}, {0xbebe6bu, HAS_FN, (void*)&Has}, {0xbeee57u, HAS_FN, (void*)&Has}};
    for (auto& c : C) { BYTE b[5]; if (!Rd(c.at, b, 5) || b[0] != 0xe8 || *(DWORD*)(b + 1) != c.was - (c.at + 5)) { Log("cargo cards off: unexpected game version\r\n"); return false; } }
    for (auto& c : C) { DWORD old; if (!VirtualProtect((void*)c.at, 5, PAGE_EXECUTE_READWRITE, &old)) return false; *(DWORD*)(c.at + 1) = (DWORD)c.now - (c.at + 5); VirtualProtect((void*)c.at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)c.at, 5); }
    Log("cargo cards on\r\n"); return true;
}
// blacktearemos_extensions.dll replaces the same movement step for its own features. Then all other helicopters go to its
// function, which goes on to the game's. Any other change of this place is refused.
static bool Chain() {
    DWORD cur, m = (DWORD)GetModuleHandleW(L"blacktearemos_extensions.dll"), pe = 0, size = 0; g_step = STEP_FN; if (!Rd(STEP_SLOT, &cur, 4) || cur == STEP_FN) return true;
    if (!m || !Rd(m + 0x3c, &pe, 4) || !Rd(m + pe + 0x50, &size, 4) || cur < m || cur >= m + size) return true; // unknown: Swap refuses it
    g_step = cur; Log("cargo planes: together with the extension\r\n"); return true;
}
#include "hold.h"
#include "drop.h"
#include "supply.h"
static bool CanJump(DWORD unit) { DWORD one; return Ready_(unit, &one, 1) > 0 || CanCrate(unit); }
#include "base.h"
#include "deploy.h"
static void NewBattle() { static int seen; const int b = Battle(); if (b == seen) return; seen = b; memset(P, 0, sizeof P); memset(g_course, 0, sizeof g_course); memset(g_met, 0, sizeof g_met); memset(g_call, 0, sizeof g_call); g_stamp = 0; memset(g_board, 0, sizeof g_board); g_dests = g_spots = 0; g_runways = 0; g_falls = 0; g_crates = g_newborns = 0; memset(g_crate_kind, 0, sizeof g_crate_kind); memset(g_stock, 0, sizeof g_stock); memset(g_giver, 0, sizeof g_giver); memset(g_wishes, 0, sizeof g_wishes); g_outs = 0; g_drive_at = 0; }
// cargo.txt:  height <LowAltitudeFlyingAltitude of the planes>
//             wheels <how far the wheels reach below the middle of the model>
//             plane <unit>, base <unit>: such a plane is bought and starts at such a base, see base.h (up to four bases, 40 planes); a number behind a plane is its own room
//             drone <unit>: a plane that only weapons with a range against helicopters may shoot at, see base.h
//             fob <unit>: a plane that shares the limit of cards with the supply base, see base.h
//             missile <unit> ballistic|stealth: what the card says about it, see card.cpp
//             crate <unit> <n>: supplies leave a plane in such crates with n each, see supply.h
//             slots <n>, then lines "<slots> <unit> <unit> ...": units that are neither infantry (1) nor an ordinary vehicle (2), see hold.h
//             high <height after the altitude button: the normal flying height of a plane>
static bool On() {
    static char text[65536], names[65536]; char *at = text, *w[3]; int v = 0, h = 0, n, low; if (!ReadData(L"wgrd_data\\cargo.txt", text, sizeof text)) return false;
    n = NextLine(at, w, 2); bool ok = n == 2 && !strcmp(w[0], "height") && Number(w[1], v) && v >= 5000 && v <= 60000;
    low = v; n = NextLine(at, w, 2); ok = ok && n == 2 && !strcmp(w[0], "high") && Number(w[1], h) && h >= v && h <= 150000; if (!ok) { Log("cargo: bad data file\r\n"); return false; }
    g_high = (float)h; n = NextLine(at, w, 2); if (n == 2 && !strcmp(w[0], "wheels") && Number(w[1], v) && v >= 0 && v <= 3000) { g_wheels = (float)v; n = NextLine(at, w, 3); } while (n >= 2 && (!strcmp(w[0], "plane") || !strcmp(w[0], "base"))) { const bool b = *w[0] == 'b'; int& c = b ? g_bases : g_plane_kinds; if (c < (b ? 4 : PLANE_KINDS)) { if (!b) g_plane_room[c] = n > 2 && Number(w[2], v) && v > 0 && v <= 64 ? v : 0; strncpy((b ? g_base_names : g_plane_names)[c++], w[1], 63); } n = NextLine(at, w, 3); } while (n == 2 && !strcmp(w[0], "drone")) { if (g_drones < 8) strncpy(g_drone_names[g_drones++], w[1], 63); n = NextLine(at, w, 3); } while (n == 2 && !strcmp(w[0], "fob")) { if (g_fob_kinds < 8) strncpy(g_fob_names[g_fob_kinds++], w[1], 63); n = NextLine(at, w, 3); } while (n == 3 && !strcmp(w[0], "missile")) { if (g_missiles < 64) { strncpy(g_missile_names[g_missiles], w[1], 63); g_missile_how[g_missiles++] = !strcmp(w[2], "ballistic") ? 1 : !strcmp(w[2], "stealth") ? 2 : 0; } n = NextLine(at, w, 3); } while (n == 3 && !strcmp(w[0], "crate") && Number(w[2], v) && v > 0 && v <= 5000) { g_crate_holds = v; if (g_crate_names < 2) strncpy(g_crate_name[g_crate_names++], w[1], 63); n = NextLine(at, w, 3); } if (n == 2 && !strcmp(w[0], "slots") && Number(w[1], v) && v > 0 && v <= 64) { g_slots = v; v = 0; strncpy(names, at, sizeof names - 1); g_names = names; }
    g_height = (float)low; Arrows(); Buttons(); return Cards() && Chain() && Swap(STEP_SLOT, g_step, (void*)&Step, "cargo planes") && (Hold(), Deployment(), g_bases ? Stocks() : (void)0, g_bases && Swap(VALID_SLOT, VALID_FN, (void*)&Valid, "airbase for cargo planes"), true);
}
}
void CargoOrder(const DWORD* units, DWORD count, const float* place) { cargo::OwnOrder(units, count, place); if (cargo::g_plane_kinds) cargo::Ordered(units, count, place); }
bool CargoStart() { return cargo::On(); }
int MissileTrait(DWORD kind) { static DWORD at[64], seen; if (!kind || !cargo::g_missiles) return 0; char path[128]; for (int again = 0; again < 2; ++again) { for (int i = 0; i < cargo::g_missiles; ++i) if (at[i] == kind) return cargo::g_missile_how[i]; if (again || seen == kind) break; seen = kind; for (int i = 0; i < cargo::g_missiles; ++i) { snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", cargo::g_missile_names[i]); at[i] = FindObject(path); } } return 0; }
int FobPlanes(DWORD* planes, DWORD* bases) { // the descriptors: 8 places for planes that are a supply base, 4 for buildings that are none
    char path[128]; for (int i = 0; i < 8; ++i) { planes[i] = 0; if (i < cargo::g_fob_kinds) { snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", cargo::g_fob_names[i]); planes[i] = FindObject(path); } }
    for (int i = 0; i < 4; ++i) { bases[i] = 0; if (i < cargo::g_bases) { snprintf(path, sizeof path, "$/GFX/Everything/%s", cargo::g_base_names[i]); bases[i] = FindObject(path); if (!bases[i]) { snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", cargo::g_base_names[i]); bases[i] = FindObject(path); } } } return cargo::g_fob_kinds;
}
bool IsDrone(DWORD id) { const DWORD u = ((DWORD (__cdecl*)(DWORD*))cargo::UNIT_FN)(&id); return u && cargo::DroneKind(*(DWORD*)(u + 4)); }
DWORD DrawArrow(DWORD manager, float x0, float y0, float x1, float y1, const BYTE* color, float size) {
    cargo::Path p; cargo::Line(p, x0, y0, cargo::Ground(x0, y0), x1, y1, cargo::Ground(x1, y1)); memcpy(p.color, color, 4); p.size = size; return cargo::Create(manager, p);
}
void EraseArrow(DWORD manager, DWORD arrow) { cargo::Mark m = {}; m.manager = manager; m.drawer[0] = arrow; cargo::Remove(m, manager); }

bool InChute(DWORD id) { return cargo::g_falls > 0 && cargo::Hangs(id); }
bool CargoFlies(DWORD id) { // only a plane that was moved in this step or the last one: a number may belong to another unit later, and in the next battle
    const DWORD clock = *(DWORD*)cargo::CLOCK; if (!clock) return false; const int now = *(int*)(clock + 0xd0); for (const auto& p : cargo::P) if (p.o && p.air && p.unit == id && now >= p.seen && now - p.seen <= 2) return true; return false;
}
bool CanDrop(DWORD kind) { if (!kind || cargo::g_slots < 1 || !cargo::g_names || !cargo::g_link) return false; cargo::Know(); for (int i = 0; i < cargo::g_jumpers; ++i) if (cargo::g_jumper[i] == kind) return true; return false; }
DWORD CargoWay(DWORD unit, float* end, float (*way)[2], int most) { return cargo::Way(unit, end, way, most); }
int CargoKinds(DWORD id, BYTE* to, BYTE* size, BYTE* full, int most) { return cargo::Kinds(id, to, size, full, most); } void CargoStep(int now) { cargo::NewBattle(); cargo::HoldStep(now); cargo::DropStep(now); cargo::SupplyStep(now); cargo::DeployStep(now); cargo::OutStep(now); cargo::EvacStep(now); } void PlaneFlown(DWORD unit, int now) { cargo::Flown(unit, now); } void WalkOut(DWORD unit, int block, int now) { cargo::SendOut(unit, block, now); } int Inside(DWORD company, int which, DWORD* unit) { const cargo::Units u = cargo::Of(company); if (unit && which < u.count) *unit = u.at[which]; return u.count; } /* how many units a company has, and one of them */  int DeployLines(float (*to)[4], int most) { return cargo::Lines_(to, most); } int CargoSlots(DWORD id) { return cargo::RoomOf(id); }
