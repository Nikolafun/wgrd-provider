#include "common.h"
#include "arrows.h"
// Cargo planes. In the mod they are transport helicopters, so the game's own orders work: move, land, load, unload. This
// file only replaces the way they move: they roll before they lift off, never hover (they circle), and land with an
// approach, a touch-down and a roll that ends exactly where the game wants the unit to stand.
// The game's state machine stays in charge. We read its current target and set the same "done" mark that its own flight
// code sets. Runs only inside the simulation step (0.2 s), with simulation values and basic arithmetic.
// A plane is recognised by its flying height (LowAltitudeFlyingAltitude in the NDF data), given in wgrd_data\cargo.txt.
namespace cargo {
static const DWORD STEP_SLOT = 0x19ba3fcu + 31 * 4, STEP_FN = 0xcf1670u, STATE_FN = 0xcd7110u, WRITE_FN = 0xcd1ab0u, UNIT_FN = 0xb9c4b0u;
static const DWORD GROUND_FN = 0xbb0ec0u, FREE_FN = 0xae3300u, TIME_FN = 0xbb04d0u, WORLD = 0x201d31cu, CLOCK = 0x201d318u;
struct Out { float move[2], height, speed[3], pad[2], rot[4], spin[3], end; }; // what the game's flight code returns, in units of 215
static_assert(offsetof(Out, rot) == 0x20 && offsetof(Out, spin) == 0x30, "helicopter result layout");
struct Target { DWORD vt; BYTE vertical, done; WORD pad; float speed, dir[2]; DWORD a, b, c; float (*point)[3]; DWORD count; };
static_assert(offsetof(Target, point) == 0x20 && offsetof(Target, count) == 0x24, "helicopter target layout");
static const float DT = 0.2f, UNIT = 215.0f, TURN = 0.07f, FINAL_SLOPE = 0.17f, RUN = 60000.0f, STOP_RUN = 52000.0f, FINAL = 135000.0f, SLOW = 14000.0f, REACHED = 15000.0f, ORBIT = 62000.0f;
enum Mode { GROUND, ROLL, CLIMB, FLY, CIRCUIT, APPROACH, ROLLOUT };
static const char* const NAME[] = {"on the ground", "takeoff", "climbing", "flying", "landing circuit", "approach", "touch-down"};
struct Plane { DWORD o, unit; int seen; bool air; Mode mode; float hx, hy, speed, pitch, bank, dx, dy, tx, ty, side, brake, ax, ay; bool circling, away, high; int tries, step; float at[3]; float ex, ey, gx, gy; bool goal, chosen; float nx, ny, vx, vy; DWORD stamp; };
static Plane P[64]; static float g_height, g_high; static int g_said;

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
static bool FreeGround(DWORD o, float x, float y) { float at[3] = {x, y, 0}; return ((bool (__fastcall*)(DWORD, void*, const float*, DWORD))FREE_FN)(o + 0x1e8, nullptr, at, 3); } // no wood, house or water for this unit
static bool OnMap(float x, float y) { const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4); return x > m[0] && y > m[1] && x < m[2] && y < m[3]; }
static bool IsCargo(DWORD o) { DWORD u = ((DWORD (__cdecl*)(DWORD))UNIT_FN)(o + 8), d = u ? *(DWORD*)(u + 4) : 0; if (!d) return false; float off = *(float*)(d + 0x18) - g_height; return off > -0.5f && off < 0.5f; }
static void Write(DWORD o, const Plane& p, float x, float y, float z) {
    alignas(16) Out r = {}; float level = Root(1 - p.pitch * p.pitch);
    r.move[0] = (x - At(o, 0x174)) / UNIT; r.move[1] = (y - At(o, 0x178)) / UNIT; r.height = z / UNIT;
    r.speed[0] = p.hx * p.speed * level / UNIT; r.speed[1] = p.hy * p.speed * level / UNIT; r.speed[2] = p.speed * p.pitch / UNIT;
    if (p.mode == GROUND || p.mode == ROLL || p.mode == ROLLOUT) r.speed[2] = 0;
    Turned(p.hx, p.hy, p.pitch, p.bank, r.rot); ((void (__fastcall*)(DWORD, void*, const Out*))WRITE_FN)(o, nullptr, &r);
}
static void Say(const Plane& p, DWORD o, const char* what) { if (++g_said <= 500) Log("CARGO %08x %s at %d,%d height %d speed %d\r\n", o, what, (int)At(o, 0x174), (int)At(o, 0x178), (int)(At(o, 0x17c) - Ground(At(o, 0x174), At(o, 0x178))), (int)p.speed); }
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
static void PickTakeoff(Plane& p, DWORD o, float x, float y) {
    float best = 1e9f; p.dx = p.hx; p.dy = p.hy;
    for (int i = -1; i < 16; ++i) {
        float dx = i < 0 ? p.hx : DIR[i][0], dy = i < 0 ? p.hy : DIR[i][1], bad = Strip(o, x, y, dx, dy, RUN) + Rise(x + dx * RUN, y + dy * RUN, dx, dy, Ground(x, y)) + 2 * (1 - (dx * p.hx + dy * p.hy));
        if (bad < best) { best = bad; p.dx = dx; p.dy = dy; }
    }
}
static void PickLanding(Plane& p, DWORD o, float x, float y) { // (x, y): the plane now
    float best = 1e9f, lx = p.tx - x, ly = p.ty - y, l = Root(lx * lx + ly * ly); const bool away = l > 200000; if (away) { lx /= l; ly /= l; } else { lx = -p.hx; ly = -p.hy; }
    for (int i = -1; i < 16; ++i) { // straight in if it is far away; otherwise fly on, turn round and come back
        float dx = i < 0 ? lx : DIR[i][0], dy = i < 0 ? ly : DIR[i][1];
        float bad = Strip(o, p.tx, p.ty, -dx, -dy, STOP_RUN) + Rise(p.tx - dx * STOP_RUN, p.ty - dy * STOP_RUN, -dx, -dy, Ground(p.tx, p.ty)) + 2 * (1 - (dx * lx + dy * ly));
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
    p.bank += (Clamp(s / TURN * 0.55f, -0.65f, 0.65f) - p.bank) * 0.25f;
}
static void Fly(Plane& p, DWORD o, float want, float height, bool low, float most) { // one step through the air
    const float above = p.high && p.mode == FLY ? g_high : g_height; // the altitude button
    float x = At(o, 0x174), y = At(o, 0x178), z = At(o, 0x17c); p.speed += Clamp(want - p.speed, -700, 700);
    if (!low) for (int i = 0; i < 4; ++i) { float g = Ground(x + p.hx * 25000 * i, y + p.hy * 25000 * i) + above; if (i == 0 || g > height) height = g; }
    float slope = Clamp((height - z) / (p.speed * (low ? 0.6f : 2.0f)), -0.3f, most); p.pitch += (slope - p.pitch) * 0.4f;
    float level = Root(1 - p.pitch * p.pitch); x += p.hx * p.speed * DT * level; y += p.hy * p.speed * DT * level; z += p.speed * DT * p.pitch;
    float floor = Ground(x, y) + At(o, 0x1c4); if (z < floor) z = floor; Write(o, p, x, y, z);
}
static void Wheels(Plane& p, DWORD o, float x, float y) { // one step on the ground
    float slope = (Ground(x + p.hx * 2500, y + p.hy * 2500) - Ground(x - p.hx * 2500, y - p.hy * 2500)) / 5000; p.pitch += (Clamp(slope, -0.2f, 0.2f) - p.pitch) * 0.5f; p.bank *= 0.5f;
    Write(o, p, x, y, Ground(x, y) + At(o, 0x1c4));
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
        Path n[2]; Lines(n, p.tx, p.ty, p.dx, p.dy);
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
            for (int i = 0; i < 2; ++i) m.drawer[i] = Create(manager, m.path[i]); if (++g_said <= 500) Log("arrow for unit %08x: %08x %08x\r\n", m.unit, m.drawer[0], m.drawer[1]);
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
    InitializeCriticalSection(&g_lock); g_arrows = true; *(DWORD*)(DRAW_CALL + 1) = (DWORD)&Draw - (DRAW_CALL + 5); VirtualProtect((void*)DRAW_CALL, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)DRAW_CALL, 5); Log("arrows on\r\n");
}

static void Preview(const Plane& p, DWORD o, float x, float y);
// Landing directions chosen by players. They arrive inside the orders, in the same step on every computer.
static struct Course { DWORD stamp; int at; float x, y, dx, dy; } g_course[64]; static DWORD g_stamp;
static const Course* Find(float x, float y) { // newest order for this place; planes of a group get places next to each other
    int now = *(int*)(*(DWORD*)CLOCK + 0xd0); const Course* r = nullptr;
    for (auto& c : g_course) { if (!c.stamp || c.at > now) continue; float d = now - c.at < 50 ? 60000.0f : 3000.0f; if (Abs(c.x - x) < d && Abs(c.y - y) < d && (!r || c.stamp > r->stamp)) r = &c; } return r;
}
static void Move(Plane& p, DWORD o, int state, Target* t, float cruise) {
    float x = At(o, 0x174), y = At(o, 0x178); const float gear = At(o, 0x1c4);
    const bool goal = t && t->count && t->point; const float* end = goal ? t->point[t->count - 1] : nullptr; const bool land = goal && state == 8;
    if (t && !goal && state != 11) t->done = 1; // "stop here" and "turn on the spot": nothing a plane could do
    if (p.mode == GROUND) {
        if (land && Abs(end[0] - x) < 6000 && Abs(end[1] - y) < 6000) { t->done = 1; Wheels(p, o, x, y); return; } // already there
        PickTakeoff(p, o, x, y); To(p, o, ROLL);
    }
    if (p.mode == ROLL) {
        float cross = p.hx * p.dy - p.hy * p.dx, dot = p.hx * p.dx + p.hy * p.dy;
        if (dot < 0.9995f && p.speed < 3000) { float s = dot > 0 ? Clamp(cross, -0.06f, 0.06f) : cross >= 0 ? 0.06f : -0.06f, c = Root(1 - s * s), nx = p.hx * c - p.hy * s, ny = p.hy * c + p.hx * s, l = Root(nx * nx + ny * ny); p.hx = nx / l; p.hy = ny / l; p.speed = 0; }
        else p.speed += SLOW * SLOW / (2 * RUN) * DT;
        x += p.hx * p.speed * DT; y += p.hy * p.speed * DT; if (p.speed >= SLOW) To(p, o, CLIMB); Wheels(p, o, x, y); return;
    }
    if (p.mode == CLIMB) { p.bank *= 0.8f; Fly(p, o, cruise, At(o, 0x17c) + 9000, true, 0.2f); if (At(o, 0x17c) - Ground(At(o, 0x174), At(o, 0x178)) > gear + 4000) To(p, o, FLY); return; }
    if (p.mode == ROLLOUT) {
        if (!land || Abs(end[0] - p.ex) > 3000 || Abs(end[1] - p.ey) > 3000) { p.dx = p.hx; p.dy = p.hy; To(p, o, ROLL); Wheels(p, o, x, y); return; } // new order: take off again
        Show(p, o); float left = (p.tx - x) * p.dx + (p.ty - y) * p.dy; p.side *= 0.92f; p.speed = Clamp(Root(2 * p.brake * left), 500, p.speed); left -= p.speed * DT;
        if (left <= 60) { p.speed = 0; p.side = left = 0; t->done = 1; To(p, o, GROUND); }
        Wheels(p, o, p.tx - p.dx * left - p.dy * p.side, p.ty - p.dy * left + p.dx * p.side); return;
    }
    if (land) {
        float mx = end[0] - p.ex, my = end[1] - p.ey;
        if (p.mode == FLY || mx * mx + my * my > 9000000.0f) {
            p.tx = p.ex = end[0]; p.ty = p.ey = end[1]; mx = p.gx - end[0]; my = p.gy - end[1];
            if (p.goal && mx * mx + my * my < 40000.0f * 40000.0f && FreeGround(o, p.gx, p.gy)) { p.tx = p.gx; p.ty = p.gy; } else if (!p.goal) p.chosen = false; // the game wants to land where the plane is now; take the place the player clicked just before
            p.goal = false; p.tries = 0; if (p.chosen) { p.dx = p.vx; p.dy = p.vy; } else PickLanding(p, o, x, y); To(p, o, CIRCUIT); float off = (y - p.ty) * p.dx - (x - p.tx) * p.dy; Side(p, off); }
        Show(p, o); float along = (x - p.tx) * p.dx + (y - p.ty) * p.dy, off = (y - p.ty) * p.dx - (x - p.tx) * p.dy, left = -STOP_RUN - along, head = p.hx * p.dx + p.hy * p.dy, rate = p.tries > 2 ? 2 * TURN : TURN; p.circling = false;
        const float r = SLOW * DT / rate; float base = Ground(p.tx, p.ty);
        if (p.mode == CIRCUIT && At(o, 0x17c) - Ground(x, y) > g_height + 12000 && along > -STOP_RUN - FINAL - 5 * At(o, 0x17c)) { // still at the normal height of a plane and too close for a straight descent: spiral down
            Steer(p, o, -p.hy * p.side, p.hx * p.side, false, TURN); Fly(p, o, SLOW + 2000, 0, false, 0.25f); return;
        }
        if (p.mode == CIRCUIT) {
            if (++p.step > 700) { p.step = 0; p.tries += 3; p.dx = -p.dx; p.dy = -p.dy; Side(p, -off); return Fly(p, o, SLOW, 0, false, 0.25f); } // stuck in a corner of the map: try from the other side
            const bool straight = along < -STOP_RUN - FINAL && head > 0; // comes from the right side already
            float ta = straight ? Clamp(along + 90000, -1e9f, -STOP_RUN) : -STOP_RUN - FINAL, to = straight ? 0 : 2.1f * r * p.side, da = ta - along, dof = to - off;
            if ((head > 0.8f && Abs(off) < 25000 && left > 60000) || (!straight && da * da + dof * dof < 20000.0f * 20000.0f) || (!straight && head < 0 && along < ta && Abs(dof) < 40000)) To(p, o, APPROACH);
            else { Steer(p, o, da * p.dx - dof * p.dy, da * p.dy + dof * p.dx, !straight, rate); Fly(p, o, straight && left > 300000 ? cruise : SLOW + 2000, 0, false, 0.25f); return; }
        }
        // Approach: follow the centre line down to the touch-down point.
        float look = head > 0 ? 38000.0f : 5000.0f; Steer(p, o, look * p.dx + off * p.dy, look * p.dy - off * p.dx, false, rate);
        if (++p.step > 5 && left < 9000 && (Abs(off) > 3500 || head < 0.94f || left < -30000)) { ++p.tries; Side(p, off); To(p, o, CIRCUIT); Say(p, o, "goes around"); Fly(p, o, cruise, 0, false, 0.25f); return; }
        float high = Clamp(left, 0, 1e9f) * FINAL_SLOPE, top = g_height; if (left < 12000) high *= 0.5f + left / 24000; // flare
        if (high > top || head < 0.7f) { Fly(p, o, SLOW, 0, false, 0.25f); return; }
        if (left < 10000) base = Ground(x + p.hx * 3000, y + p.hy * 3000); // the strip may lie lower or higher than its end
        Fly(p, o, SLOW, base + gear + high, true, 0.2f); x = At(o, 0x174); y = At(o, 0x178);
        if (left < 9000 && At(o, 0x17c) - Ground(x, y) < gear + 150) {
            p.side = (y - p.ty) * p.dx - (x - p.tx) * p.dy; float run = (p.tx - x) * p.dx + (p.ty - y) * p.dy; if (run < 8000) run = 8000;
            p.hx = p.dx; p.hy = p.dy; p.brake = p.speed * p.speed / (2 * run); To(p, o, ROLLOUT);
        }
        return;
    }
    if (p.mode != FLY) To(p, o, FLY);
    if (goal && state == 11 && t->speed == 0) { // the altitude button: "stay here at another height". It switches between low flight and the normal height of a plane.
        p.high = !p.high; t->done = 1; Say(p, o, p.high ? "altitude: high" : "altitude: low"); Steer(p, o, p.hx, p.hy, false, TURN); Fly(p, o, cruise, 0, false, 0.25f); return;
    }
    if (goal && state == 11) {
        const Course* c = Find(end[0], end[1]); const bool other = p.nx != end[0] || p.ny != end[1];
        if (other || (c && c->stamp > p.stamp)) { // new target: how would the plane land there? Worked out on every computer, shown only to the player who asked.
            Plane q = p; float lx = end[0] - x, ly = end[1] - y, l = Root(lx * lx + ly * ly); if (l > 1) { q.hx = lx / l; q.hy = ly / l; } q.tx = p.nx = end[0]; q.ty = p.ny = end[1]; PickLanding(q, o, end[0] - q.hx * REACHED, end[1] - q.hy * REACHED); p.vx = q.dx; p.vy = q.dy;
            p.chosen = c && (c->dx || c->dy); p.stamp = g_stamp; if (p.chosen) { p.vx = c->dx; p.vy = c->dy; Say(p, o, "direction chosen by the player"); }
        }
        Preview(p, o, end[0], end[1]); float wx = end[0] - x, wy = end[1] - y; p.circling = false; if (wx * wx + wy * wy < REACHED * REACHED) { t->done = 1; p.gx = end[0]; p.gy = end[1]; p.goal = true; } else { t->done = 0; p.goal = false; }
        Steer(p, o, wx, wy, true, TURN); Fly(p, o, cruise, 0, false, 0.25f); return;
    }
    if (!p.circling) { p.circling = true; p.ax = x; p.ay = y; Say(p, o, "circles"); } // nothing to do: circle around this place
    float rx = x - p.ax, ry = y - p.ay, n = Root(rx * rx + ry * ry), pull; if (n < 1) { rx = p.hy; ry = -p.hx; n = 1; } rx /= n; ry /= n; pull = Clamp((ORBIT - n) / 30000, -1, 1);
    if (n < ORBIT * 0.5f) Steer(p, o, p.hx, p.hy, false, TURN); else Steer(p, o, -ry + rx * pull, rx + ry * pull, false, TURN);
    Fly(p, o, SLOW + 3000, 0, false, 0.25f);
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
static const DWORD MOVE = 3, UNLOAD = 5; static volatile LONG g_armed; static volatile DWORD g_air[64], g_group[64]; static volatile bool g_buttons; // g_air: interface ids of our planes in the air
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
    g_group[k] = air ? L[k].id : 0; g_air[k] = air ? InterfaceId(unit) : 0;
}
struct Ids { DWORD a, b; const DWORD* at; DWORD count; }; // the game's list of selected companies
static bool AllInAir(const Ids* l) {
    if (!l || !l->at || !l->count || l->count > 64) return false;
    for (DWORD i = 0; i < l->count; ++i) { bool found = false; for (int k = 0; k < 64; ++k) if (l->at[i] && (g_air[k] == l->at[i] || g_group[k] == l->at[i])) found = true; if (!found) return false; } return true;
}
static void Refused(const Ids* l) { if (++g_said <= 500) Log("unload: at once, %d selected, first %08x, planes in the air %08x %08x\r\n", l ? l->count : 0, l && l->at && l->count ? l->at[0] : 0, g_air[0], g_group[0]); }
typedef void (__fastcall *PressFn)(DWORD panel, void* edx, DWORD button); static const DWORD PRESS_FN = 0x12090d0u, CLICK_FN = 0x1209430u, GIVE_FN = 0xbd77a0u;
static void Let();
static void __fastcall Press(DWORD panel, void* edx, DWORD button) { // interface thread: an order button or its key
    if (button && *(DWORD*)(button + 0x30) == UNLOAD) {
        DWORD view = *(DWORD*)(panel + 0x10), selection = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr); const Ids* l = selection ? ((const Ids* (__fastcall*)(DWORD, void*))0x1318dc0u)(selection, nullptr) : nullptr;
        // Not through the Move button: the game refuses that button for helicopters. Start "choose a place" directly.
        if (AllInAir(l)) {
            Let(); g_armed = 1; if (++g_said <= 500) Log("unload: choose a place\r\n"); DWORD manager = ((DWORD (__fastcall*)(DWORD, void*))0x51a500u)(view, nullptr);
            ((void (__fastcall*)(DWORD, void*, DWORD))0x1358d50u)(manager, edx, MOVE); return;
        } else Refused(l);
    }
    g_armed = 0; RouteDrop(); ((PressFn)PRESS_FN)(panel, edx, button);
}
static void __fastcall Picture(DWORD manager, void* edx, DWORD type) { // interface thread: a click on the picture of the cargo
    DWORD selection = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(*(DWORD*)(manager + 8), nullptr); const Ids* l = selection ? ((const Ids* (__fastcall*)(DWORD, void*))0x1318dc0u)(selection, nullptr) : nullptr;
    LONG arm = type == UNLOAD && AllInAir(l); Let(); g_armed = arm; if (arm) { type = MOVE; if (++g_said <= 500) Log("unload: choose a place (picture)\r\n"); } else Refused(l);
    ((void (__fastcall*)(DWORD, void*, DWORD))0x1358d50u)(manager, edx, type);
}
// Press, pull, release: the plane stops where the button went down and lands in the direction of the pull.
static const DWORD MOUSE_SLOT = 0x1a02d14u, MOUSE_FN = 0x12078c0u, EXEC_CALL = 0xb2bf20u, EXEC_FN = 0xb30fd0u; static const float MARK = 3e7f, SPAN = 1e6f;
static float g_way[16][2]; static LONG g_in, g_out; // directions on their way from the interface to the simulation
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
    if (InterlockedExchange(&g_armed, 0)) {
        float* w = g_way[g_in & 15]; w[0] = w[1] = 0; if (g_arrows) { EnterCriticalSection(&g_lock); if (g_drag.held && Abs(at[0]) < 1e7f && Abs(at[1]) < 1e7f && Pull(at[0], at[1])) { w[0] = g_drag.dx; w[1] = g_drag.dy; to[0] = g_drag.x; to[1] = g_drag.y; } LeaveCriticalSection(&g_lock); }
        if (++g_said <= 500) Log(w[0] || w[1] ? "unload: place and direction chosen\r\n" : "unload: place clicked\r\n"); InterlockedIncrement(&g_in);
    }
    Let(); ((void (__fastcall*)(DWORD, void*, const float*, DWORD))CLICK_FN)(policy, edx, to, queue);
}
static DWORD __cdecl Give(DWORD type, DWORD a, DWORD b, DWORD companies, DWORD targets, DWORD queue) { // simulation thread: the click arrives
    const bool unload = type == MOVE && g_out != g_in; float second[2]; // every order has a second point (for lines of units). It carries the direction here; Exec takes it out again.
    if (unload) { const float* w = g_way[g_out & 15]; second[0] = MARK + w[0] * SPAN; second[1] = MARK + w[1] * SPAN; b = (DWORD)second; type = 0x20; } // 0x20: the same order as a plain right click, which helicopters accept
    DWORD r = ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD))GIVE_FN)(type, a, b, companies, targets, queue);
    if (unload) { InterlockedIncrement(&g_out); ((void (__cdecl*)(DWORD, DWORD, DWORD))0xcfe1d0u)(UNLOAD, companies, 1); if (++g_said <= 500) Log("unload: fly there and unload\r\n");
        const Ids* l = (const Ids*)companies; const float* at = (const float*)a; if (g_arrows && l && l->at && at) { EnterCriticalSection(&g_lock); for (DWORD i = 0; i < l->count && i < 16; ++i) { for (auto& w : g_wish) if (w.id == l->at[i]) w.id = 0; g_wish[g_next++ & 15] = {l->at[i], at[0], at[1]}; } LeaveCriticalSection(&g_lock); }
    }
    return r;
}
static void __fastcall Exec(DWORD item, void* edx, DWORD units, DWORD targets, const float* a, const float* b, DWORD c, DWORD d, DWORD e) { // simulation thread of every computer: the order is carried out
    float plain[2];
    if (b[0] > MARK / 2 && b[0] < 2 * MARK && b[1] > MARK / 2 && b[1] < 2 * MARK) {
        float dx = (b[0] - MARK) / SPAN, dy = (b[1] - MARK) / SPAN, l = Root(dx * dx + dy * dy); if (l > 0.5f) { dx /= l; dy /= l; } else dx = dy = 0;
        ++g_stamp; g_course[g_stamp & 63] = {g_stamp, *(int*)(*(DWORD*)CLOCK + 0xd0), a[0], a[1], dx, dy}; plain[0] = a[0]; plain[1] = a[1]; b = plain;
    }
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, const float*, const float*, DWORD, DWORD, DWORD))EXEC_FN)(item, edx, units, targets, a, b, c, d, e);
}
static void Buttons() {
    static const struct { DWORD at, was; void* now; } C[6] = {{EXEC_CALL, EXEC_FN, (void*)&Exec}, {0x11dcc5du, 0x1358d50u, (void*)&Picture}, {0x120921eu, PRESS_FN, (void*)&Press}, {0x1203f0cu, PRESS_FN, (void*)&Press}, {0x120795au, CLICK_FN, (void*)&Click}, {0x1209248u, GIVE_FN, (void*)&Give}};
    for (auto& c : C) { BYTE b[5]; if (!Rd(c.at, b, 5) || b[0] != 0xe8 || *(DWORD*)(b + 1) != c.was - (c.at + 5)) { Log("unload button off: unexpected game version\r\n"); return; } }
    DWORD slot = 0, was; if (!Rd(MOUSE_SLOT, &slot, 4) || slot != MOUSE_FN || !VirtualProtect((void*)MOUSE_SLOT, 4, PAGE_READWRITE, &was)) { Log("unload button off: unexpected game version\r\n"); return; }
    *(DWORD*)MOUSE_SLOT = (DWORD)&Mouse; VirtualProtect((void*)MOUSE_SLOT, 4, was, &was);
    for (auto& c : C) { DWORD old; if (!VirtualProtect((void*)c.at, 5, PAGE_EXECUTE_READWRITE, &old)) return; *(DWORD*)(c.at + 1) = (DWORD)c.now - (c.at + 5); VirtualProtect((void*)c.at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)c.at, 5); }
    g_buttons = true; Log("unload button on\r\n");
}

static bool Mine(int state) { return state == 3 || state == 6 || state == 7 || state == 8 || state == 10 || state == 11; } // in the air and in control
static Plane* Get(DWORD o, bool& fresh) {
    int now = *(int*)(*(DWORD*)CLOCK + 0xd0); DWORD unit = *(DWORD*)(o + 8); Plane* spare = &P[0]; fresh = false;
    static int last; if (now < last) { memset(P, 0, sizeof P); memset(g_course, 0, sizeof g_course); g_stamp = 0; } last = now; // a new battle: nothing from the armory or an earlier battle may remain, or two computers could differ
    for (auto& p : P) { if (p.o == o && p.unit == unit && now >= p.seen && now - p.seen < 20 && Abs(At(o, 0x174) - p.at[0]) + Abs(At(o, 0x178) - p.at[1]) + Abs(At(o, 0x17c) - p.at[2]) < 3000) { p.seen = now; return &p; } if (p.o == o) p.o = 0; }
    for (auto& p : P) if (!p.o || p.seen > now || now - p.seen > 100) { spare = &p; break; }
    memset(spare, 0, sizeof *spare); spare->o = o; spare->unit = unit; spare->seen = now; fresh = true; return spare;
}
typedef void (__fastcall *StepFn)(DWORD o, void* edx);
static DWORD g_step; // the movement step without our planes: the game's function, or the one the extension put in its place
static void One(DWORD o, void* edx, Plane& p, bool fresh) {
    int& state = *(int*)(o + 0x160); float x = At(o, 0x174), y = At(o, 0x178), z = At(o, 0x17c);
    if (fresh) {
        const float* q = (const float*)(o + 0x1a0); float hx = 1 - 2 * (q[2] * q[2] + q[3] * q[3]), hy = 2 * (q[1] * q[2] + q[0] * q[3]), n = Root(hx * hx + hy * hy); if (n > 0.01f) { p.hx = hx / n; p.hy = hy / n; } else p.hx = 1;
        bool down = !Mine(state) || z - Ground(x, y) < At(o, 0x1c4) + 300; p.mode = down ? GROUND : FLY; p.speed = down ? 0 : SLOW; Say(p, o, "new"); if (g_said <= 500) Log("  state %d wheels %d\r\n", state, (int)At(o, 0x1c4));
    }
    if (!Mine(state)) { // on the ground, starting its engines, or shot down: the game's own code
        if (state == 2 || state == 9) { p.mode = GROUND; p.speed = 0; }
        ((StepFn)g_step)(o, edx); if (Mine(state) && p.mode == GROUND) { At(o, 0x174) = x; At(o, 0x178) = y; At(o, 0x17c) = z; } return;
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
    bool fresh; Plane& p = *Get(o, fresh); One(o, edx, p, fresh);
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
// cargo.txt:  height <LowAltitudeFlyingAltitude of the planes>
//             high <height after the altitude button: the normal flying height of a plane>
static bool On() {
    static char text[1024]; char *at = text, *w[2]; int v = 0, h = 0, n; if (!ReadData(L"wgrd_data\\cargo.txt", text, sizeof text)) return false;
    n = NextLine(at, w, 2); bool ok = n == 2 && !strcmp(w[0], "height") && Number(w[1], v) && v >= 5000 && v <= 60000;
    n = NextLine(at, w, 2); ok = ok && n == 2 && !strcmp(w[0], "high") && Number(w[1], h) && h >= v && h <= 150000; if (!ok) { Log("cargo: bad data file\r\n"); return false; }
    g_high = (float)h;
    g_height = (float)v; Arrows(); Buttons(); return Cards() && Chain() && Swap(STEP_SLOT, g_step, (void*)&Step, "cargo planes");
}
}
bool CargoStart() { return cargo::On(); }
DWORD DrawArrow(DWORD manager, float x0, float y0, float x1, float y1, const BYTE* color, float size) {
    cargo::Path p; cargo::Line(p, x0, y0, cargo::Ground(x0, y0), x1, y1, cargo::Ground(x1, y1)); memcpy(p.color, color, 4); p.size = size; return cargo::Create(manager, p);
}
void EraseArrow(DWORD manager, DWORD arrow) { cargo::Mark m = {}; m.manager = manager; m.drawer[0] = arrow; cargo::Remove(m, manager); }

bool CargoFlies(DWORD id) { for (const auto& p : cargo::P) if (p.o && p.air && p.unit == id) return true; return false; }
