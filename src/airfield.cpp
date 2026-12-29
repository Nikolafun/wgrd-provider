#include "common.h"
// Ground takeoff and landing. The game puts a plane far behind the entry point of its side, already flying towards it, and
// lets a returning plane climb until it vanishes. On the Mud Fight Airfield map the entry points are the starts of two
// runways. A plane that arrives in line with a runway is moved to its start, held on the ground, rolls and climbs, then
// the game flies it. When such a plane is evacuated, it flies an approach, lands, rolls out and stops, and only then the
// game takes it back. Landing gear and the height of the parked plane come from the game's own functions.
// Runs only inside the game's simulation step (0.2 s) and uses only simulation values and basic arithmetic.
namespace airfield {
static const DWORD PLANE_VT = 0x19ba120u, PLACE_SLOT = PLANE_VT + 29 * 4, STEP_SLOT = PLANE_VT + 31 * 4, PLACE_FN = 0xcefad0u, STEP_FN = 0xcf10d0u;
static const DWORD GEAR_FN = 0xcd19c0u, PARK_FN = 0xcdfbb0u, GROUND_FN = 0xbb0ec0u, WORLD = 0x201d31cu, LEFT_FN = 0xd2d850u, UNITS_FN = 0x6e11a0u;
struct Pose { float pos[3]; float pad; float rot[4]; float vel[3]; float a[3], b[3], c[3]; BYTE flag; }; // rot is w, x, y, z
static_assert(offsetof(Pose, rot) == 0x10 && offsetof(Pose, vel) == 0x20 && offsetof(Pose, flag) == 0x50, "plane pose layout");
struct Runway { float x, y, z, dx, dy; }; // start of the roll, ground height, direction
static Runway RUNWAY[8]; static int g_runways; // from the data file
static const float DT = 0.2f, ROLL = 70000.0f, SIDE = 2600.0f, BEHIND = 900000.0f, BESIDE = 30000.0f, ROLL_TIME = 10.0f, LIFT = 2 * ROLL / ROLL_TIME;
static const int WAIT = 10, GAP = 10, CLIMB = 35, TILT = 10, SPEED_UP = 25, GEAR_UP = 8; // steps
static const float GEAR_GUESS = 250.0f; // height of a parked plane if the game cannot tell it
// Landing, in the opposite direction: touch down near the far end, roll back to the start.
static const float TOUCH = 78000.0f, STOP = 12000.0f, LINED = 230000.0f, MEET = 360000.0f, CRUISE = 28000.0f, OVER = 14000.0f, TURN = 0.075f;
enum Mode { TAKEOFF, JOIN, APPROACH, ROLLOUT, PARKED };
struct Flight { DWORD plane, unit, seen; Mode mode; int runway, lane, wait, step, climb; float along, speed, full, height, gear, tilt; bool gear_known; float hx, hy, pitch, bank, side; };
static Flight F[32]; static DWORD g_steps; static LONG g_said;
struct Home { DWORD plane, unit; int runway; float full; bool called; }; static Home H[64]; static int g_home; // planes that took off here

// --- plain math; no library functions, so every computer gets the same bits
static float Root(float v) { return v > 0 ? __builtin_sqrtf(v) : 0; }
static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void Mul(const float* a, const float* b, float* o) {
    float w = a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3], x = a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2];
    float y = a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1], z = a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0]; o[0] = w; o[1] = x; o[2] = y; o[3] = z;
}
static void Half(float c, float s, float& w, float& v) { // cosine and sine of half the angle, exact enough near 180 degrees too
    if (c >= 0) { w = Root((1 + c) * 0.5f); v = s / (2 * w); } else { v = Root((1 - c) * 0.5f); if (s < 0) v = -v; w = s / (2 * v); }
}
// Rotation of a plane that points along (hx, hy), nose up by the sine "pitch", banked by the sine "bank" (positive: left wing down).
static void Turned(float hx, float hy, float pitch, float bank, float* rot) {
    float y[4] = {}, p[4] = {}, b[4] = {}, t[4], v; Half(hx, hy, y[0], y[3]);
    Half(Root(1 - pitch * pitch), pitch, p[0], v); p[2] = -v; Half(Root(1 - bank * bank), bank, b[0], v); b[1] = -v; Mul(y, p, t); Mul(t, b, rot);
}

// --- the game's own functions
static void Gear(DWORD o, bool down) { ((void (__fastcall*)(DWORD, void*, DWORD))GEAR_FN)(o, nullptr, down ? 11 : 3); } // same call as for a plane shown in the armory
static float Ground(const float* pos) { return ((float (__fastcall*)(DWORD, void*, const float*, DWORD))GROUND_FN)(*(DWORD*)WORLD, nullptr, pos, 0); }
static void Park(DWORD o, Pose* out, const Pose* in) { ((void* (__fastcall*)(DWORD, void*, Pose*, const Pose*))PARK_FN)(o, nullptr, out, in); }

static void Say(const char* what, const Flight& f, const Pose* p) {
    if (++g_said <= 600) Log("PLANE %08x %s: runway %d lane %d at %d,%d height %d speed %d\r\n", f.plane, what, f.runway, f.lane, (int)p->pos[0], (int)p->pos[1], (int)(p->pos[2] - RUNWAY[f.runway].z), (int)f.speed);
}
static Flight* Find(DWORD plane) { for (auto& f : F) if (f.plane == plane) return &f; return nullptr; }
static Flight* Free(int runway, int* busy) {
    Flight* r = nullptr; if (busy) *busy = 0;
    for (auto& g : F) {
        if (g.plane && g_steps - g.seen > 4000) g.plane = 0;
        if (busy && g.plane && g.runway == runway && g.mode == TAKEOFF && g.along < ROLL * 0.5f) ++*busy;
        if (!g.plane && !r) r = &g;
    }
    return r;
}
static float Lane(int lane) { return SIDE * (lane & 1 ? (lane + 1) / 2 : -(lane / 2)); }
static void Write(const Flight& f, Pose* p, float x, float y, float z, float pitch, float bank) {
    float v = f.speed < 1 ? 1 : f.speed, level = Root(1 - pitch * pitch); // never exactly zero: the game divides by the speed
    p->pos[0] = x; p->pos[1] = y; p->pos[2] = z; p->vel[0] = f.hx * v * level; p->vel[1] = f.hy * v * level; p->vel[2] = v * pitch;
    for (int i = 0; i < 3; ++i) p->a[i] = p->b[i] = p->c[i] = 0;
    Turned(f.hx, f.hy, pitch, bank, p->rot);
}
// Asks the game how high this plane stands on its wheels, and how far its nose points up then.
static void Wheels(Flight& f, float x, float y) {
    if (f.gear_known) return; const Runway& r = RUNWAY[f.runway]; Pose in = {}, out = {}; in.pos[0] = x; in.pos[1] = y; in.pos[2] = r.z; Turned(f.hx, f.hy, 0, 0, in.rot);
    Park(f.plane, &out, &in); float ground = Ground(in.pos), h = out.pos[2] - ground, n = 2 * (out.rot[1] * out.rot[3] - out.rot[0] * out.rot[2]);
    if (h > 20 && h < 2000 && n > -0.3f && n < 0.4f) { f.gear = h; f.tilt = n; f.gear_known = true; if (++g_said <= 600) Log("  wheels: height %d, nose %d/1000\r\n", (int)h, (int)(n * 1000)); }
}
static void OnGround(const Flight& f, Pose* p) {
    const Runway& r = RUNWAY[f.runway]; float off = Lane(f.lane) + f.side, k = Clamp((float)f.climb / TILT, 0, 1), pitch = f.tilt + (0.26f - f.tilt) * k; if (f.mode != TAKEOFF) pitch = f.tilt;
    Write(f, p, r.x + r.dx * f.along - r.dy * off, r.y + r.dy * f.along + r.dx * off, r.z + f.gear + f.height, pitch, 0);
}

// Planes that the game is already moving. A plane that is not in this list has just entered the battle.
static struct Seen { DWORD plane, unit, seen; float x, y; } K[256]; // the unit too: a new plane may get the memory of one that is gone, on this computer alone
static Seen* Look(DWORD plane, bool& known) {
    int spare = 0; known = false;
    for (int i = 0; i < 256; ++i) { if (K[i].plane == plane) { const DWORD unit = *(DWORD*)(plane + 8); known = K[i].unit == unit && g_steps - K[i].seen < 4000; K[i].unit = unit; return &K[i]; } if (g_steps - K[i].seen > g_steps - K[spare].seen) spare = i; }
    K[spare].plane = plane; K[spare].unit = *(DWORD*)(plane + 8); return &K[spare];
}
static bool Flying(DWORD o) { DWORD s = *(DWORD*)(o + 0x164); return s >= 3 && s <= 5; }
static bool Enter(DWORD o, const char* how) {
    Pose* p = (Pose*)(o + 0x170); if (Flight* old = Find(o)) old->plane = 0;
    float v = Root(p->vel[0]*p->vel[0] + p->vel[1]*p->vel[1] + p->vel[2]*p->vel[2]), side = BESIDE; int best = -1;
    for (int i = 0; i < g_runways && v >= 100.0f; ++i) { // behind the start, in line with the runway and flying forward
        const Runway& r = RUNWAY[i]; float x = p->pos[0] - r.x, y = p->pos[1] - r.y, along = x * r.dx + y * r.dy, off = y * r.dx - x * r.dy; if (off < 0) off = -off;
        if (along > -BEHIND && along < 6000.0f && off < side && p->vel[0] * r.dx + p->vel[1] * r.dy > 0) { best = i; side = off; }
    }
    if (++g_said <= 600) Log("PLANE %08x new (%s) at %d,%d,%d speed %d runway %d\r\n", o, how, (int)p->pos[0], (int)p->pos[1], (int)p->pos[2], (int)v, best);
    if (best < 0) return false;
    int busy; Flight* f = Free(best, &busy); if (!f) return false; const Runway& r = RUNWAY[best];
    memset(f, 0, sizeof *f); f->plane = o; f->unit = *(DWORD*)(o + 8); f->mode = TAKEOFF; f->runway = best; f->lane = busy % 5; f->wait = WAIT + GAP * busy; f->seen = g_steps;
    f->full = v; f->hx = r.dx; f->hy = r.dy; f->gear = GEAR_GUESS;
    OnGround(*f, p); *(Pose*)(o + 0x300) = *p; return true;
}
static void Takeoff(Flight& f, Pose* p) {
    const float lift = f.full < LIFT ? f.full : LIFT; // speed at the end of the roll
    if (f.wait > 0) { --f.wait; Gear(f.plane, true); Wheels(f, p->pos[0], p->pos[1]); }
    else if (f.along < ROLL) { // constant acceleration
        if (!f.step) Say("starts rolling", f, p);
        ++f.step; f.speed = Clamp(lift * lift / (2 * ROLL) * DT * f.step, 0, lift); f.along += f.speed * DT; if (f.along >= ROLL) Say("lifts off", f, p);
    } else {
        if (++f.climb == GEAR_UP) Gear(f.plane, false);
        f.speed = f.climb >= SPEED_UP ? f.full : lift + (f.full - lift) * ((float)f.climb / SPEED_UP);
        float s = 0.26f * Clamp((float)f.climb / TILT, 0, 1); f.along += f.speed * DT * Root(1 - s * s); f.height += f.speed * DT * s;
    }
    OnGround(f, p);
    if (f.climb >= CLIMB) {
        Say("handed back to the game", f, p); Home* h = &H[g_home++ & 63]; for (auto& i : H) if (i.unit == f.unit && i.plane == f.plane) h = &i;
        *h = {f.plane, f.unit, f.runway, f.full, false}; f.plane = 0;
    }
}
static void Return(Flight& f, Pose* p) {
    const Runway& r = RUNWAY[f.runway]; float x = p->pos[0], y = p->pos[1], z = p->pos[2], ex = x - r.x, ey = y - r.y;
    float along = ex * r.dx + ey * r.dy, off = ey * r.dx - ex * r.dy; // position seen from the start of the runway
    if (f.mode == ROLLOUT || f.mode == PARKED) {
        if (f.mode == ROLLOUT) {
            f.speed -= LIFT * LIFT / (2 * (TOUCH - STOP)) * DT; if (f.speed < 400) f.speed = 400;
            f.along -= f.speed * DT; f.side *= 0.94f; if (f.along <= STOP) { f.speed = 0; f.mode = PARKED; f.wait = 15; Say("stopped", f, p); }
        } else if (f.wait > 0) --f.wait;
        OnGround(f, p); return;
    }
    // Where to steer: first to a point in front of the runway, then along the centre line towards the touch-down point.
    float ta, to; const bool lined = f.hx * r.dx + f.hy * r.dy < -0.5f;
    if (f.mode == JOIN && ((along > LINED && lined && (off < 0 ? -off : off) < 60000 && along < 600000) || ((along - MEET) * (along - MEET) + (off - f.height) * (off - f.height) < 60000.0f * 60000.0f))) { f.mode = APPROACH; Say("on approach", f, p); }
    if (f.mode == JOIN) { ta = MEET; to = f.height; } else { ta = along - Clamp((along - TOUCH) * 0.35f, 22000, 60000); to = 0; } // f.height: side offset of the first point
    float wx = (ta - along) * r.dx - (to - off) * r.dy, wy = (ta - along) * r.dy + (to - off) * r.dx, n = Root(wx * wx + wy * wy); if (n > 1) { wx /= n; wy /= n; } else { wx = f.hx; wy = f.hy; }
    float cross = f.hx * wy - f.hy * wx, dot = f.hx * wx + f.hy * wy, s = dot > 0 ? Clamp(cross, -TURN, TURN) : cross >= 0 ? TURN : -TURN, c = Root(1 - s * s);
    float nx = f.hx * c - f.hy * s, ny = f.hy * c + f.hx * s, len = Root(nx * nx + ny * ny); f.hx = nx / len; f.hy = ny / len;
    f.bank += (Clamp(s / TURN * 0.7f, -0.7f, 0.7f) - f.bank) * 0.25f;
    const float left = along - TOUCH, lift = f.full < LIFT ? f.full : LIFT; // distance to the touch-down point
    const float fast = f.full < 21000 ? f.full : 21000; // faster planes slow down first, or they could not turn tightly enough
    float want = f.mode == APPROACH && left < 150000 ? lift + (fast - lift) * Clamp((left - 20000) / 130000, 0, 1) : fast; f.speed += Clamp(want - f.speed, -900, 900);
    float high = r.z + f.gear + (f.mode == APPROACH ? Clamp(left * 0.17f, 0, CRUISE) : CRUISE);
    if (f.mode == JOIN || left > 60000) for (int i = 0; i < 4; ++i) { // stay above the hills below and ahead
        float at[3] = {x + f.hx * 30000 * i, y + f.hy * 30000 * i, z}, g = Ground(at) + OVER; if (g > high) high = g;
    }
    if (f.mode == APPROACH && left < 90000 && f.step++ % 5 == 0) { Gear(f.plane, true); Wheels(f, x, y); }
    float ahead = f.speed * (left < 60000 && f.mode == APPROACH ? 0.6f : 2.0f), slope = Clamp((high - z) / ahead, -0.35f, 0.5f); if (f.mode == APPROACH && left < 12000 && slope < -0.06f && z - r.z < 2500) slope = -0.06f; // flare
    if (f.mode == APPROACH && left < 20000 && (off > 3000 || off < -3000 || left < -30000 || z - r.z > 9000)) { // not lined up: go around
        f.mode = JOIN; f.step = 0; f.height = off > 0 ? 70000.0f : -70000.0f; Gear(f.plane, false); Say("goes around", f, p);
    }
    f.pitch += (slope - f.pitch) * 0.4f; float level = Root(1 - f.pitch * f.pitch), nose = f.mode == APPROACH && left < 40000 ? f.pitch + 0.12f : f.pitch;
    x += f.hx * f.speed * DT * level; y += f.hy * f.speed * DT * level; z += f.speed * DT * f.pitch;
    if (f.mode == APPROACH && z <= r.z + f.gear + 40 && left < 20000) { // wheels on the ground
        f.mode = ROLLOUT; f.along = (x - r.x) * r.dx + (y - r.y) * r.dy; f.lane = 0; f.height = 0; f.side = (y - r.y) * r.dx - (x - r.x) * r.dy; f.hx = -r.dx; f.hy = -r.dy; f.speed = f.speed < LIFT ? f.speed : LIFT; Say("touches down", f, p); OnGround(f, p); return;
    }
    if (f.mode == APPROACH && left < 0) { z = r.z + f.gear + (z - r.z - f.gear) * 0.6f; } // do not float along the runway
    Write(f, p, x, y, z, nose, f.bank);
}
static void Begin(DWORD o, Home& h) { // evacuation of a plane that took off here
    Flight* f = Free(h.runway, nullptr); if (!f) return; Pose* p = (Pose*)(o + 0x170); const Runway& r = RUNWAY[h.runway];
    float vx = p->vel[0], vy = p->vel[1], v = Root(vx * vx + vy * vy), all = Root(vx * vx + vy * vy + p->vel[2] * p->vel[2]); if (!(v > 1)) return;
    memset(f, 0, sizeof *f); f->plane = o; f->unit = h.unit; f->mode = JOIN; f->runway = h.runway; f->seen = g_steps; f->hx = vx / v; f->hy = vy / v; f->full = h.full; f->speed = all; f->gear = GEAR_GUESS;
    f->pitch = Clamp(p->vel[2] / all, -0.35f, 0.5f); float off = (p->pos[1] - r.y) * r.dx - (p->pos[0] - r.x) * r.dy; f->height = off > 0 ? 70000.0f : -70000.0f; Say("returns", *f, p);
}
typedef void (__fastcall *PlaceFn)(void* self, void* edx, DWORD a, DWORD b);
static void NewBattle(); static void __fastcall Place(void* self, void* edx, DWORD a, DWORD b) {
    NewBattle(); DWORD o = (DWORD)self, before = *(DWORD*)(o + 0x164); ((PlaceFn)PLACE_FN)(self, edx, a, b); if (Flight* old = Find(o)) old->plane = 0; for (auto& h : H) if (h.plane == o) h.plane = 0;
    bool known; Seen* s = Look(o, known); s->plane = 0; // a new life of this object: the first real step looks at it again
    if (before <= 1 && Flying(o) && Enter(o, "placed")) { s->plane = o; s->seen = g_steps; s->x = ((Pose*)(o + 0x170))->pos[0]; s->y = ((Pose*)(o + 0x170))->pos[1]; }
}
typedef void (__fastcall *StepFn)(void* self, void* edx);
static void NewBattle() { static int seen; const int b = Battle(); if (b == seen) return; seen = b; memset(F, 0, sizeof F); memset(H, 0, sizeof H); memset(K, 0, sizeof K); g_home = 0; g_steps = 0; }
static void __fastcall Step(void* self, void* edx) {
    NewBattle(); DWORD o = (DWORD)self; Pose* p = (Pose*)(o + 0x170); ++g_steps; Flight* f = Find(o);
    if (f && !Flying(o)) { Say("ended early", *f, p); f->plane = 0; f = nullptr; }
    if (!f) { // the game flies the plane. While we move it, the game's own step is left out: it cannot handle a standing plane.
        ((StepFn)STEP_FN)(self, edx); if (!Flying(o) || (p->pos[0] * p->pos[0] + p->pos[1] * p->pos[1] < 1000000.0f)) return;
        bool known; Seen* s = Look(o, known); float mx = p->pos[0] - s->x, my = p->pos[1] - s->y; s->seen = g_steps; s->x = p->pos[0]; s->y = p->pos[1];
        if (!known || mx * mx + my * my > 60000.0f * 60000.0f) { if (Enter(o, known ? "moved" : "first step")) { s->x = p->pos[0]; s->y = p->pos[1]; } return; }
        for (auto& h : H) if (h.plane == o && h.called && h.unit == *(DWORD*)(o + 8)) { h.called = false; Begin(o, h); }
        return;
    }
    f->seen = g_steps; bool known; Seen* s = Look(o, known); if (f->mode == TAKEOFF) Takeoff(*f, p); else Return(*f, p); s->seen = g_steps; s->x = p->pos[0]; s->y = p->pos[1];
}
// The game asks in every step of an evacuation: is this group of planes gone? Our answer for a plane from a runway is
// "no" until it has landed and stopped. All other planes keep the game's own rule (height or time).
typedef bool (__cdecl *LeftFn)(const WORD* group, void* data); static LeftFn g_left; // continues the replaced function
static bool __cdecl Left(const WORD* group, void* data) {
    struct { DWORD* at; DWORD count; } all = {}, units = {}; DWORD kinds = *(DWORD*)0x201e6a0u, box = kinds ? *(DWORD*)(0x2026f10u + 4 * *(DWORD*)(kinds + 0x1f8)) : 0;
    if (box) ((void (__fastcall*)(DWORD, void*, void*, DWORD))*(DWORD*)(*(DWORD*)box + 0x3c))(box, nullptr, &all, 0);
    DWORD one = all.at && *group < all.count ? all.at[*group] : 0; if (one) ((void (__fastcall*)(DWORD, void*, void*))UNITS_FN)(one, nullptr, &units);
    bool ours = false, waiting = false;
    for (DWORD i = 0; units.at && i < units.count && i < 32; ++i) {
        for (auto& f : F) if (f.plane && f.unit == units.at[i]) { ours = true; if (f.mode != PARKED || f.wait > 0) waiting = true; }
        for (auto& h : H) if (h.plane && h.unit == units.at[i] && g_steps) { bool busy = false; for (auto& f : F) if (f.plane == h.plane) busy = true; if (!busy) { ours = waiting = true; h.called = true; } }
    }
    if (!ours) {
        const bool r = g_left(group, data); static struct { DWORD unit; int from; bool done; } W[32]; static int next; const DWORD clock = *(DWORD*)0x201d318u, first = units.at && units.count ? units.at[0] : ~0u; const int now = clock ? *(int*)(clock + 0xd0) : 0; int k = 0; while (k < 32 && (W[k].unit != first || now < W[k].from || now - W[k].from > 1500)) ++k; // only for the log
        if (first != ~0u) { static int said; if (k == 32) { k = next++ % 32; W[k] = {first, now, false}; if (++said <= 60) Log("evac: plane %08x flies away, step %d, the game waits until step %d at most\r\n", first, now, data ? *(int*)((DWORD)data + 8) : 0); } if (r && !W[k].done) { W[k].done = true; if (++said <= 60) Log("evac: plane %08x is away for the game after %d steps\r\n", first, now - W[k].from); for (DWORD i = 0; i < units.count && i < 8; ++i) PlaneFlown(units.at[i], now); } }
        return r;
    }
    if (!waiting) for (DWORD i = 0; i < units.count && i < 32; ++i) { for (auto& f : F) if (f.plane && f.unit == units.at[i]) { if (++g_said <= 600) Log("PLANE %08x back in the airport\r\n", f.plane); f.plane = 0; } for (auto& h : H) if (h.unit == units.at[i]) h.plane = 0; }
    return !waiting;
}
static bool Detour() { // jump at the start of the function; the first five bytes are whole instructions
    static const BYTE want[5] = {0x55, 0x8b, 0xec, 0x6a, 0xff}; BYTE cur[5]; DWORD old; if (!Rd(LEFT_FN, cur, 5) || memcmp(cur, want, 5)) { Log("landing off: unexpected game version\r\n"); return false; }
    BYTE* t = (BYTE*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!t) return false;
    memcpy(t, want, 5); t[5] = 0xe9; *(DWORD*)(t + 6) = LEFT_FN + 5 - ((DWORD)t + 10); g_left = (LeftFn)t; if (!VirtualProtect((void*)LEFT_FN, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(volatile DWORD*)(LEFT_FN + 1) = (DWORD)&Left - (LEFT_FN + 5); *(volatile BYTE*)LEFT_FN = 0xe9; VirtualProtect((void*)LEFT_FN, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)LEFT_FN, 5); Log("landing on\r\n"); return true;
}
// airfield.txt:  runway <x> <y> <ground height> <direction x> <direction y>    positions in 1/1000, direction in 1/1000000
static bool Load() {
    static char text[8192]; if (!ReadData(L"wgrd_data\\airfield.txt", text, sizeof text)) { Log("airfield: no data file\r\n"); return false; }
    char *at = text, *w[6]; int n, v[5];
    while ((n = NextLine(at, w, 6)) >= 0) {
        bool ok = n == 6 && !strcmp(w[0], "runway") && g_runways < 8; for (int i = 0; ok && i < 5; ++i) ok = Number(w[i + 1], v[i]);
        float dx = ok ? v[3] / 1000000.0f : 0, dy = ok ? v[4] / 1000000.0f : 0, len = dx * dx + dy * dy;
        if (!ok || len < 0.999f || len > 1.001f) { Log("airfield: bad data line\r\n"); g_runways = 0; return false; }
        RUNWAY[g_runways++] = {v[0] / 1000.0f, v[1] / 1000.0f, v[2] / 1000.0f, dx, dy};
    }
    Log("airfield: %d runways\r\n", g_runways); return g_runways > 0;
}
static bool On() {
    if (!Load()) { Detour(); return false; } // the evacuation is only watched then, for the log
    DWORD v; if (!Rd(PLACE_SLOT, &v, 4) || v != PLACE_FN || !Rd(STEP_SLOT, &v, 4) || v != STEP_FN) { Log("ground takeoff off: unexpected game version\r\n"); return false; }
    return Swap(STEP_SLOT, STEP_FN, (void*)&Step, "takeoff steps") && Swap(PLACE_SLOT, PLACE_FN, (void*)&Place, "takeoff start") && Detour();
}
}
bool AirfieldStart() { return airfield::On(); }
