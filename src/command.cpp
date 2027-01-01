#include "common.h"
#include "ways.h"
#include "paint.h"
#include "arrows.h"
// Command units like in newer games of the series.
// 1. Every chosen command unit (list in the mod's NDF data) raises the veterancy of friendly units around it by one level, while they are near.
//    A unit module has two numbers: its level, and a malus that is taken off whenever the game looks the level up (used for
//    tired units in campaigns). We lower the malus by one. The real level and the experience points stay untouched, and the
//    game's own limit at the highest level still holds.
// 2. Chosen command units also hold a command zone while they drive inside it.
//    The game counts a commander only when it stands ("active" mark in its commander module). For chosen units inside a
//    zone the mark is set just while the game counts, and put back afterwards.
// Both run inside the simulation step, use simulation values only and give the same result on every computer.
namespace command {
static const DWORD WORLD = 0x201d31cu, CLOCK = 0x201d318u, KINDS = 0x201e6a0u, BOXES = 0x2026f10u, LEVELS = 0x2026c0cu, UNIT_VT = 0x19a8858u;
static const DWORD EXPERIENCE = 0x68, PLACE = 0xac, COMMANDER = 0x20c, LABEL = 0x1a0, COMPANY = 0x148; // which module: offsets in the table at KINDS
static const DWORD ZONES_CALL = 0xbdb36cu, ZONES_FN = 0xbc5690u, DRAW_CALL = 0xbb3e56u, LABEL_MODULE_VT = 0x19ae5f8u, LABEL_PICTURE_VT = 0x1987b48u, LABEL_SLOT = 0x19ff320u, LABEL_DRAW = 0x11be510u, ICONS_VT = 0x19ff5bcu;
static const float METRE = 520.0f / 7; // the interface shows 175 m for 13000 units
struct Arr { DWORD* at; DWORD count; }; 
struct Seen { DWORD id; bool leader; float x, y; DWORD label; }; static Seen N[160]; static int g_new; static void Place(DWORD world); // what the player's team should see
static bool g_smile, g_on, g_circle = true; static DWORD g_icon = 55, g_unit[256]; static int g_units; static float g_radius; static char g_name[8][32]; static int g_names, g_said; static CRITICAL_SECTION g_lock; static bool g_ring;

static Arr Active(DWORD kind, DWORD slot = 0x3c) { // modules of all units that are on the map (not of those inside a transport), by unit number
    Arr a = {}; DWORD kinds = *(DWORD*)KINDS, box = kinds ? *(DWORD*)(BOXES + 4 * *(DWORD*)(kinds + kind)) : 0;
    if (box) ((void (__fastcall*)(DWORD, void*, Arr*, void*))*(DWORD*)(*(DWORD*)box + slot))(box, nullptr, &a, nullptr); return a;
}
static Arr Idle(DWORD kind) { // the other list of the same call: modules of units that are not on the map now
    Arr a = {}, b = {}; DWORD kinds = *(DWORD*)KINDS, box = kinds ? *(DWORD*)(BOXES + 4 * *(DWORD*)(kinds + kind)) : 0;
    if (box) ((void (__fastcall*)(DWORD, void*, Arr*, Arr*))*(DWORD*)(*(DWORD*)box + 0x3c))(box, nullptr, &a, &b); return b;
}
static float Now() { return ((float (__cdecl*)())0xbb04d0u)(); } // time of the battle in seconds
static DWORD Of(const Arr& a, DWORD id) { return a.at && (id & 0xffff) < a.count ? a.at[id & 0xffff] : 0; }
static bool PutUnit(DWORD id, float x, float y) { // for the unseen unit the camera of the armory looks at
    const Arr a = Active(PLACE); for (DWORD i = 0; a.at && i < a.count; ++i) { const DWORD m = a.at[i]; if (!m || *(DWORD*)(m + 8) != id) continue; float* p = (float*)(m + 0x30); p[0] = x; p[1] = y; p[2] = ((float (__fastcall*)(DWORD, void*, const float*, DWORD))0xbb0ec0u)(*(DWORD*)WORLD, nullptr, p, 1); return true; }
    return false;
}
static DWORD Unit(DWORD id) { return ((DWORD (__fastcall*)(DWORD*, void*))0xb00690u)(&id, nullptr); }
// While the player places a unit, or gives an order, the interface shows it on the map: these are whole units with all modules, but only this computer has them. In the network a real unit has a number from 0xc0000000 on,
// such a picture of one a small number. The simulation must never look at them: up to 0.94 a command unit that was only being placed raised the real units around it, and could hold a zone, on one computer alone (desync of 29 Dec).
static bool Ghost(DWORD id) { const DWORD e = ((DWORD (__fastcall*)(DWORD*, void*))0xb006d0u)(&id, nullptr), name = e ? *(DWORD*)(e + 0x1c) : 0; return name && name < 0xc0000000u; }
static DWORD Player(DWORD unit) { return ((DWORD (__fastcall*)(DWORD, void*))0xb00700u)(unit + 0x24, nullptr); }
static int Side(DWORD player) { return player ? ((int (__fastcall*)(DWORD, void*))0xb79a10u)(player, nullptr) : -1; }
static float Ground(const float* at) { return ((float (__fastcall*)(DWORD, void*, const float*, DWORD))0xbb0ec0u)(*(DWORD*)WORLD, nullptr, at, 0); }
static bool Armed(DWORD unit) { // has it a weapon at all? A command vehicle without one raises nobody and holds no zone while it drives
    const DWORD n = *(DWORD*)(unit + 0x30) & 0x7ffffff, *list = *(const DWORD**)(unit + 0x34); for (DWORD k = 0; list && k < n && k < 128; ++k) if (const DWORD m = list[2 * k + 1]; m && *(DWORD*)m == 0x19bf3a8u) return true; return false;
}
static bool Named(DWORD unit) { // is this one of the units from the mod's NDF data, or from the data file (AliasName, plain text)?
    if (!Armed(unit)) return false; DWORD d = *(DWORD*)(unit + 0xdc); if (!d || *(DWORD*)d != UNIT_VT) return false; for (int i = 0; i < g_units; ++i) if (g_unit[i] == d) return true; DWORD s = *(DWORD*)(d + 0x68); if (!s) return false;
    DWORD n = *(DWORD*)(s + 0x1c); const wchar_t* t = *(DWORD*)(s + 0x20) >= 8 ? *(const wchar_t**)(s + 0xc) : (const wchar_t*)(s + 0xc);
    for (int i = 0; i < g_names; ++i) { DWORD k = 0; while (k < n && g_name[i][k] && t[k] == (wchar_t)g_name[i][k]) ++k; if (!g_name[i][k] && (k == n || t[k] == L' ')) return true; } return false;
}

// --- veterancy
static struct { DWORD id; int malus; bool on; } T[65536]; // by unit number
struct Leader { float x, y; int side; DWORD id; };
static void Raise(DWORD e, DWORD unit, int to) {
    int& malus = *(int*)(e + 0x14); malus = to; ((void (__fastcall*)(DWORD, void*))0xa969e0u)(e, nullptr); // tell the interface
    int type = ((int (__fastcall*)(DWORD, void*))0xa72d10u)(unit, nullptr); if (type != 2 && type != 3) return; // vehicles turn faster with experience; the game stores that value, so store the new one, as it does after a promotion
    DWORD level = ((DWORD (__fastcall*)(DWORD, void*, int, int))0xc9be20u)(*(DWORD*)LEVELS, nullptr, *(int*)(e + 0x10), malus), o = ((DWORD (__fastcall*)(DWORD, void*))0xa73de0u)(unit, nullptr);
    if (level && o) ((void (__fastcall*)(DWORD, void*, DWORD, float))0xb1b870u)(o, nullptr, 9, *(float*)(level + 0x40));
}
// Finds the name label of each raised unit. A label belongs to a company (one to four units), so go through the company.
// Only the label's address is kept, to compare it while labels are drawn. It is never used to reach anything.
static void Freights(DWORD world);
static void Labels() {
    const Arr l = Active(LABEL, 0x40), c = Active(COMPANY); int raised = 0, found = 0;
    for (int i = 0; i < g_new; ++i) if (!N[i].leader) {
        ++raised; DWORD m = Of(l, N[i].id), v[3] = {}; if (!m) { DWORD k = Of(c, N[i].id); if (k) m = Of(l, *(DWORD*)(k + 0x10)); }
        if (!m || *(DWORD*)m != LABEL_MODULE_VT || !(m = *(DWORD*)(m + 0x10)) || !Rd(m, v, 4) || v[0] != LABEL_PICTURE_VT || !Rd(m + 0x1d8, v + 1, 4) || !v[1] || !Rd(v[1], v + 2, 4)) continue; // not shown yet
        N[i].label = v[2]; ++found;
    }
    static int said = -1; if (raised && found != said && ++g_said <= 300) { said = found; Log("smileys: %d raised units, %d labels found\r\n", raised, found); }
}
static void Veterancy(int mine) {
    static Leader L[256]; int leaders = 0; const Arr c = Active(COMMANDER), p = Active(PLACE), x = Active(EXPERIENCE);
    for (DWORD i = 0; i < c.count && leaders < 256; ++i) {
        DWORD m = c.at[i], unit = m ? Unit(*(DWORD*)(m + 8)) : 0, at = m ? Of(p, *(DWORD*)(m + 8)) : 0; if (!unit || !at || !Named(unit) || Ghost(*(DWORD*)(m + 8))) continue; // only units with the command upgrade: the same list as for zones
        L[leaders].x = *(float*)(at + 0x30); L[leaders].y = *(float*)(at + 0x34); L[leaders].side = Side(Player(unit)); L[leaders].id = *(DWORD*)(m + 8); if (L[leaders].side >= 0) ++leaders;
    }
    for (int k = 0; g_ring && k < leaders && g_new < 16; ++k) if (L[k].side == mine) N[g_new++] = {L[k].id, true, L[k].x, L[k].y, 0};
    int now_on = 0, changed = 0;
    for (DWORD i = 0; i < x.count && i < 65536; ++i) {
        DWORD e = x.at[i]; if (!e) continue; DWORD id = *(DWORD*)(e + 8), unit = Unit(id), at = Of(p, id); if (!unit || !at || Ghost(id)) continue;
        // The game can build this module anew (units that get in and out, split units), with the old malus or without it. A
        // malus below zero never comes from the game itself, so it always means: raised already.
        int& malus = *(int*)(e + 0x14); bool on = malus < 0 || (T[i].id == id && T[i].on && T[i].malus == malus); if (malus < -1) malus = -1;
        bool want = false; int side = -2; const float* v = (const float*)(at + 0x30); const float r = on ? g_radius * 1.03f : g_radius; // a little further out, so nothing flickers at the edge
        if (!Of(c, id) && v[2] - Ground(v) < 12000) // command units do not raise each other; planes fly too high
            for (int k = 0; k < leaders && !want; ++k) { float dx = v[0] - L[k].x, dy = v[1] - L[k].y; if (dx * dx + dy * dy < r * r) { if (side == -2) side = Side(Player(unit)); want = side == L[k].side; } }
        if (want != on) { Raise(e, unit, malus + (want ? -1 : 1)); ++changed; if (++g_said <= 300) Log("veterancy: unit %08x %s, level %d, malus now %d\r\n", id, want ? "raised" : "back to normal", *(int*)(e + 0x10), malus); }
        T[i].id = id; T[i].on = want; T[i].malus = malus; if (want && g_ring && side == mine && g_new < 160) N[g_new++] = {id, false, v[0], v[1], 0};
        if (T[i].on) ++now_on;
    }
    if (g_smile && g_new) Labels();
    if (changed && ++g_said <= 300) Log("veterancy: %d command units, %d units raised\r\n", leaders, now_on);
}

// --- flight recorder for steerable missiles (test version only): writes to the log what a missile does, twice per second. It
// changes nothing.
static void Flight() {
    static int step, lines; if (++step % 3 || lines > 1500) return; const Arr p = Active(PLACE); DWORD names = *(DWORD*)0x2026170u; if (!names) return; const DWORD key = *(DWORD*)(names + 0x1b0);
    for (DWORD i = 0; i < p.count; ++i) {
        DWORD at = p.at[i], unit = at ? Unit(*(DWORD*)(at + 8)) : 0, m = 0; if (!unit) continue; DWORD n = *(DWORD*)(unit + 0x30) & 0x7ffffff; const DWORD* list = *(const DWORD**)(unit + 0x34); if (!list || n > 128) continue;
        for (DWORD k = 0; k < n; ++k) if (list[2 * k] == key) m = list[2 * k + 1]; if (!m) continue; DWORD v[45] = {}, h[140] = {}, a[62] = {}; if (!Rd(m, v, 0xb4) || v[0] != 0x19b9e40u) continue;
        const bool ok = Rd(v[42], h, 0x230); Rd(v[5], a, 0xf8); const float* q = (const float*)(at + 0x30); const float* w = (const float*)&v[10]; const float* d = (const float*)h; ++lines;
        Log("flight %d %08x at %d %d high %d mode %d | goal %d %d %d f58 %d t1c %08x t24 %08x b40 %x b4c %x b54 %x | mover %d state %d gone %d of %d dir %d %d %d speed %d | forget %x\r\n", *(int*)(*(DWORD*)CLOCK + 0xd0), *(DWORD*)(unit + 0x20),
            (int)q[0], (int)q[1], (int)(q[2] - Ground(q)), *(int*)(at + 0xe4), (int)w[0], (int)w[1], (int)w[2], (int)*(float*)&v[22], v[7], v[9], v[16], v[19], v[21], ok, ok ? (int)h[88] : -1, (int)d[107], (int)*(float*)&v[17],
            (int)(d[104] * 100), (int)(d[105] * 100), (int)(d[106] * 100), (int)d[120], a[61]);
    }
}

struct Path { float from[3], to[3]; BYTE color[4]; }; // the part that the drawer's own "set points" function reads
static bool Alive(DWORD manager, DWORD d) { const DWORD* list = *(const DWORD**)(manager + 0x14); for (DWORD i = 0, n = *(DWORD*)(manager + 0x18); i < n; ++i) if (list[i] == d) return true; return false; }
#include "routes.h"

// --- steerable missiles. The game's own missile step (FLIGHT_FN) gives a missile up (state 3, "past its target") when the target
// is no longer in front of the nose. A missile that first climbs straight up or is sent to another place by its player is
// given up far too early, and the extension then refuses every order. For missiles that belong to a company (= those a player
// can select; the game itself has none) the old state is put back, except at the end of a dive.
static const DWORD FLIGHT_CALL = 0xcf4019u, FLIGHT_FN = 0xced810u, MISSILE_VT = 0x19b9e40u, MOVER_VT = 0x19b9da4u;
// Such a missile also flies a real arc: up at a fixed angle, over the top, down on the target. The game's own mover has a mode that
// brings a missile to a given place in one step and turns its nose along the way (state 6, normally used for the last step).
// We work out that place in every step. A new order (ground or unit) gives a new arc from where the missile is now.
static const DWORD MOVE_SLOT = 0x19b9e28u, MOVE_FN = 0xcf2ba0u; static const float STEP = 0.2f, LAUNCH = 1.2f; static DWORD g_move;
// Waypoints. An order given with Shift is added to the missile's line instead of replacing it. If it is on its way to an attack, the new
// places are flown first and the attack stays last. The order travels as usual, only its place is moved by less than a metre onto a mark that says
// "with Shift", so every computer in the battle understands it the same way.
struct Goal { float p[3]; DWORD unit, mode; bool move; };
static const float MARK = 256, MARK_X = 77, MARK_Y = 179;
static float Down(float v) { int i = (int)v; return (float)(i > v ? i - 1 : i); }
static bool Marked(const float* p) { const float x = p[0] - Down(p[0] / MARK) * MARK - MARK_X, y = p[1] - Down(p[1] / MARK) * MARK - MARK_Y; return x > -2 && x < 2 && y > -2 && y < 2; }
struct Arc { Goal now, line[12]; int n; float raw[2]; DWORD id; int seen; int born; float was[2]; float d[3], want, speed, bend; bool boost, fresh; bool planned, up, steep, fall, low, live, away, dry; float fuel, gone; float first[2]; DWORD first_unit; float curve; Goal last; Way way; int which, next, late; DWORD ammo, team, owner; float at[3]; bool home; float level, from, dip, slope, reach, base, top; }; static Arc A[64];
static float Root(float v) { __asm__("sqrtss %1, %0" : "=x"(v) : "x"(v)); return v; }
static DWORD Of(DWORD kind, DWORD id) { return Of(Active(kind), id); }
// It is heavy: it leaves the launcher slowly, needs some seconds to its full speed, starts and ends a turn gradually and turns at most TURN
// per step (about 17 degrees per second). A target inside such a wide curve is flown away from first. In a straight dive it gets faster and faster.
// Only an order that points at the ground or at a unit (launch, fire position, attack) ends in a dive. A move click has its goal up in the
// air; the missile then climbs to its cruise height, flies there level and circles over the place until it gets another order.
static const float TURN = 0.06f, DIVE = 6, CRUISE = 160000, AGILE = 0.3f, TOP = 60000; // AGILE: planned missiles at the top (above TOP), about 85 degrees per second
static void Limit(float& c, float& s, float most) { // a turn as cosine and sine, at most "most" (small angle)
    const float cm = 1 - most * most / 2; if (c < cm) { s = s < 0 ? -most : most; c = cm; }
}
static bool Up(const Arc* a, const float* g) { return g[2] - Ground(g) > (a->low ? 13000 : 40000); } // a move click means a place up in the air: 104000 above the ground, or as high as the missile flies (26000 for a low one). A target is on the ground
static bool Next(Arc* a, DWORD m, float rest, float ahead, float top, bool fresh) { // true: another goal now
    float* gm = (float*)(m + 0x28); DWORD &unit = *(DWORD*)(m + 0x1c), &mode = *(DWORD*)(m + 0x58); const float x = gm[0] - a->raw[0], y = gm[1] - a->raw[1]; bool other = fresh;
    const bool move = unit == ~0u && Up(a, gm);
    if (!fresh && unit != ~0u && unit == a->now.unit) { memcpy(a->now.p, gm, 12); } // the target drives
    else if (fresh || x * x + y * y > 4e6f || move != a->now.move) {
        Goal g = {{gm[0], gm[1], gm[2]}, unit, mode, move}; const bool line = !fresh && Marked(gm);
        if (!line) { a->n = 0; a->now = g; other = true; }
        else if (!a->now.move) { if (move) { a->line[0] = a->now; a->n = 1; } a->now = g; other = true; }
        else if (a->n && !a->line[a->n - 1].move) { if (!move) a->line[a->n - 1] = g; else if (a->n < 12) { a->line[a->n] = a->line[a->n - 1]; a->line[a->n - 1] = g; ++a->n; } }
        else if (a->n < 12) a->line[a->n++] = g;
        static int said; if (line && ++said <= 40) Log("arc: missile %08x got a waypoint, %d in line\r\n", a->id, a->n);
    }
    const bool past = a->low ? ahead < 0 && rest < 150000 && rest < 2000.0f * ++a->late : rest < 2 * top * STEP / 0.06f && ahead < 0; // a low missile turns back to a place, but not forever
    if (a->n && a->now.move && !other && (rest < 30000 || past)) { a->now = a->line[0]; for (int i = 1; i < a->n; ++i) a->line[i - 1] = a->line[i]; --a->n; other = true; }
    if (other) a->late = 0;
    if (other && !a->now.move) a->born = *(int*)(*(DWORD*)CLOCK + 0xd0); // time counts from the attack
    memcpy(gm, a->now.p, 12); if (unit != a->now.unit && !(unit == ~0u && !a->n && !a->now.move)) unit = a->now.unit; mode = a->now.mode; a->raw[0] = gm[0]; a->raw[1] = gm[1]; return other;
}
// A missile from a launcher with planned routes: which route is it? (the nearest launcher of the same player; the missile starts in its tubes)
static bool Board(Arc* a, const float* p) {
    if (!g_rack_kinds) return false; const Arr all = Active(PLACE); const DWORD mine = Unit(a->id), owner = mine ? Player(mine) : 0; DWORD best = 0; float close = 20000.0f * 20000.0f;
    for (DWORD i = 0; i < all.count; ++i) { const DWORD at = all.at[i], unit = at ? Unit(*(DWORD*)(at + 8)) : 0; if (!RackUnit(unit) || Player(unit) != owner || Ghost(*(DWORD*)(at + 8))) continue; const float x = *(float*)(at + 0x30) - p[0], y = *(float*)(at + 0x34) - p[1], q = x * x + y * y; if (q < close || (q == close && best && Named2(*(DWORD*)(at + 8)) < Named2(best))) { close = q; best = *(DWORD*)(at + 8); } }
    if (!best) return false; const DWORD home = Unit(best); a->fall = !PointsOf(home); a->live = LiveOf(home); a->low = !a->fall; a->level = PointsOf(home) == -2 ? 170000.0f : 0; /* also from a truck: it climbs out of the tube and then flies low */ Rack* r = RackOf(best, false); if (r && r->count && r->taken < r->quota) { a->which = r->mine[r->taken]; a->way = r->way[a->which]; r->last = *(int*)(*(DWORD*)CLOCK + 0xd0); ++r->taken; }
    static int said; if (++said <= 60) Log("route: missile %08x of launcher %08x flies %d places%s\r\n", a->id, best, a->way.n, a->way.own ? " to its own marker" : ""); return true;
}
// The spread of the mod's data (DispersionAtMinRange, DispersionAtMaxRange): the place it flies to lies somewhere in a circle of that size around the marker. Worked out from the step, the place of the launch and the marker, so it is the same on every computer (the missile's number is not).
static const float SPREAD_FULL = 8000 * METRE; // the whole circle from 8 km on. Up to 0.97 only from 20 km on: at the distances of a battle most of them hit their marker
static void Scatter(const Arc* a, const float* p, float* to) {
    float near_, far_; if (!a->ammo || !Rd(a->ammo + 0x9c, &near_, 4) || !Rd(a->ammo + 0xa0, &far_, 4) || !(near_ >= 0 && near_ < 40000 && far_ >= 0 && far_ < 40000)) return;
    float way = Root((to[0] - p[0]) * (to[0] - p[0]) + (to[1] - p[1]) * (to[1] - p[1])) / SPREAD_FULL; if (way > 1) way = 1; const float most = near_ + (far_ - near_) * way; if (most < 2) return;
    DWORD h = ((DWORD)a->born * 31u + (DWORD)(int)p[0] * 7919u + (DWORD)(int)p[1] * 104729u + (DWORD)a->which) * 2654435761u ^ (DWORD)(int)to[0] * 40503u ^ (DWORD)(int)to[1] * 69069u; float x = 0, y = 0;
    for (int i = 0; i < 16; ++i) { h ^= h << 13; h ^= h >> 17; h ^= h << 5; x = (float)(int)(h & 0xffff) / 32768 - 1; y = (float)(int)(h >> 16) / 32768 - 1; if (x * x + y * y <= 1) break; x = y = 0; }
    { const float q = Root(x * x + y * y), w = q > 0.01f ? (0.35f + 0.65f * q) / q : 1; x *= w; y *= w; } // never closer than a third of the circle
    to[0] += x * most; to[1] += y * most; static int said; if (++said <= 40) Log("spread: missile %08x lands %d,%d m beside its marker, circle %d m\r\n", a->id, (int)(x * most / METRE), (int)(y * most / METRE), (int)(most / METRE));
}
static void Follow(Arc* a, DWORD m, const float* p, bool fresh, float top) { // the way of a planned missile; the player's orders do not reach it
    float* gm = (float*)(m + 0x28); DWORD &unit = *(DWORD*)(m + 0x1c), &mode = *(DWORD*)(m + 0x58); Goal& g = a->last; bool other = fresh;
    if (fresh) { memcpy(g.p, gm, 12); g.unit = unit; g.mode = mode; g.move = false; if (a->way.own) { g.p[0] = a->way.goal[0]; g.p[1] = a->way.goal[1]; } Scatter(a, p, g.p); g.unit = ~0u; g.p[2] = Ground(g.p); } // it flies to a place on the ground. A click on a unit means the place where that unit was at the launch: nothing guides it there
    memcpy(gm, g.p, 12); unit = g.unit; mode = g.mode;
    if (!fresh && a->next < a->way.n) {
        const float x = a->way.p[a->next][0] - p[0], y = a->way.p[a->next][1] - p[1], rest = Root(x * x + y * y);
        const bool behind = x * a->d[0] + y * a->d[1] < 0; if (behind && a->up && rest < 150000) ++a->late; // it turns back to a place it could not reach at once, but not forever
        if (rest < 30000 || (behind && a->up && rest < 1000.0f * a->late)) { ++a->next; a->late = 0; other = true; static int said; if (++said <= 100) Log("route: missile %08x passed place %d of %d\r\n", a->id, a->next, a->way.n); if (a->next == a->way.n) a->born = *(int*)(*(DWORD*)CLOCK + 0xd0); }
    }
    if (a->next < a->way.n) { const float* w = a->way.p[a->next]; a->now = {{w[0], w[1], 0}, ~0u, g.mode, true}; a->now.p[2] = Ground(a->now.p) + 104000; } else a->now = g;
    a->n = a->way.n - a->next; a->fresh = other;
}
// A missile that the player may guide himself (Points + 100 in the mod's data): it flies its plan until it gets an order. From then on it does what it is told, low above the ground.
static bool Taken(Arc* a, DWORD m) {
    const float* gm = (const float*)(m + 0x28); const DWORD unit = *(DWORD*)(m + 0x1c), mode = *(DWORD*)(m + 0x58); auto other = [&](float x, float y, DWORD u) { const float p = gm[0] - x, q = gm[1] - y; return p * p + q * q > 4e6f || u != unit; };
    if (!other(a->last.p[0], a->last.p[1], a->last.unit) || !other(a->first[0], a->first[1], a->first_unit)) return false; // what we wrote there ourselves, or the order it was launched with
    a->planned = false; a->n = 0; Goal end = a->last; end.move = false; // the rest of the plan becomes its line of places, the target last; an order with Shift is added to it, any other one replaces it (Next)
    if (a->next < a->way.n) { a->now.move = true; for (int i = a->next + 1; i < a->way.n; ++i) { Goal g = a->now; g.p[0] = a->way.p[i][0]; g.p[1] = a->way.p[i][1]; g.p[2] = Ground(g.p) + 104000; a->line[a->n++] = g; } a->line[a->n++] = end; } else a->now = end;
    a->next = a->way.n; a->raw[0] = a->last.p[0]; a->raw[1] = a->last.p[1]; (void)mode;
    static int said; if (++said <= 40) Log("guided: missile %08x taken over by its player, %s %d,%d%s\r\n", a->id, unit == ~0u && Up(a, gm) ? "sent to" : "attacks", (int)gm[0], (int)gm[1], Marked(gm) ? ", with Shift" : ""); return true;
}
// Fuel of such a missile: a way in units. The plan it was launched with is always possible, with something to spare. When the fuel is gone it blows up in the air where it is: the game's own mark of a missile that has gone off (it is taken off the map in the next step), without its explosion, so nothing is hurt. The picture is made in Bursts.
static float g_fuel = 12000 * METRE;
static void Burn(Arc* a, DWORD m, const float* p, bool fresh) {
    if (fresh) { float way = 0, x = p[0], y = p[1]; for (int i = 0; i <= a->way.n; ++i) { const float* q = i < a->way.n ? a->way.p[i] : a->last.p; way += Root((q[0] - x) * (q[0] - x) + (q[1] - y) * (q[1] - y)); x = q[0]; y = q[1]; } a->fuel = way * 1.3f > g_fuel ? way * 1.3f : g_fuel; a->gone = 0; return; }
    a->gone += a->speed * STEP; const float u = a->now.p[0] - p[0], v = a->now.p[1] - p[1]; const bool last = !a->now.move && u * u + v * v < 60000.0f * 60000.0f && u * a->d[0] + v * a->d[1] > 0; // it is about to hit: let it
    if (!a->dry && !last && a->gone >= a->fuel) {
        a->dry = true; a->planned = false; a->n = 0; a->away = false; *(BYTE*)(m + 0x4c) = 1;
        static int said; if (++said <= 40) Log("fuel: missile %08x has none left after %d m, blows up\r\n", a->id, (int)(a->gone / METRE));
    }
}
// A destroyed launcher stays on the map as a wreck with the same number. The game does not shoot at it any more (byte 0x40 of the unit, tested for every
// target), and a wreck gets another place module, one that is not in the map's register of units (InGeoDb in its descriptor).
static bool Wreck(DWORD unit, DWORD at) { DWORD d = 0; BYTE in = 1; return !*(BYTE*)(unit + 0x40) || (Rd(at + 4, &d, 4) && d && Rd(d + 0x20, &in, 1) && !in); }
// Where the player's planes come onto the map: for the lines of a plane that still waits. The place where the last one appeared; before the first one, the
// edge of the map behind his units.
static float g_entry[2]; static int g_entry_how; // 0 unknown, 1 guess, 2 seen
static void Entry(const Arr& p, const Arr& wait, DWORD me) {
    static DWORD out[256]; static int outs; auto high = [](DWORD at) { return *(float*)(at + 0x38) - Ground((const float*)(at + 0x30)) > 15000; };
    for (int i = 0; i < outs; ++i) if (const DWORD at = Of(p, out[i])) if (high(at)) { g_entry[0] = *(float*)(at + 0x30); g_entry[1] = *(float*)(at + 0x34); g_entry_how = 2; }
    outs = 0; for (DWORD i = 0; i < wait.count && outs < 256; ++i) { const DWORD at = wait.at[i], id = at ? *(DWORD*)(at + 8) : 0, u = at ? Unit(id) : 0; if (u && !Of(p, id) && Player(u) == me) out[outs++] = id; }
    if (g_entry_how) return; float x = 0, y = 0; int n = 0; for (DWORD i = 0; i < p.count; ++i) { const DWORD at = p.at[i], u = at ? Unit(*(DWORD*)(at + 8)) : 0; if (u && Player(u) == me && !high(at)) { x += *(float*)(at + 0x30); y += *(float*)(at + 0x34); ++n; } }
    if (!n) return; x /= n; y /= n; const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4), d[4] = {x - m[0], y - m[1], m[2] - x, m[3] - y}; int k = 0; for (int i = 1; i < 4; ++i) if (d[i] < d[k]) k = i;
    if (k & 1) y = m[k]; else x = m[k]; g_entry[0] = x; g_entry[1] = y; g_entry_how = 1;
}
static void Plans(DWORD id, float x, float y) { // the lines of one launcher: what it still has to fire
    const Rack* r = RackOf(id, false); if (!r || !r->count) return; for (int k = r->taken; k < r->quota && g_shows < 40; ++k) { const int j = r->mine[k]; const Way& v = r->way[j]; Show s = {}; s.kind = j % 4; s.n = 1; s.p[0][0] = x; s.p[0][1] = y; for (int e = 0; e < v.n; ++e) memcpy(s.p[s.n++], v.p[e], 8); if (v.own) memcpy(s.p[s.n++], v.goal, 8); else if (r->aim[0] || r->aim[1]) memcpy(s.p[s.n++], r->aim, 8); else s.open = true; g_show[g_shows++] = s; }
}
// In every step: the player's launchers for the clicks, the routes for the drawing.
static void Guided(int now); static void Reaches(int now, DWORD me); static void Barrels(DWORD me); static void PaintReach(DWORD manager);
static void RoutesNew() { static int seen; const int b = Battle(); if (b != seen) { memset(R, 0, sizeof R); memset(A, 0, sizeof A); g_entry_how = 0; } seen = b; } // before anything of a battle is written down: orders, missiles, steps
static void Routes() {
    RoutesNew(); const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); const DWORD w = *(DWORD*)WORLD, me = *(DWORD*)(w + 0x64);
    Guided(now); if (!g_routes || !g_rack_kinds) { g_mines = g_shows = g_hides = 0; return; } const Arr p = Active(PLACE), c = Active(COMPANY); EnterCriticalSection(&g_cs); g_mines = g_shows = 0; g_show_world = w;
    const Arr hp = Active(0x38); auto dead = [&](DWORD id, DWORD unit, DWORD at) { const DWORD h = Of(hp, id); return Wreck(unit, at) || (h && *(float*)(h + 0x194) > 0 && *(float*)(h + 0x194) <= *(float*)(h + 0x19c)); }; // a plane that was shot down is no wreck yet while it falls
    for (auto& r : R) if (r.id && r.hold) { // on every computer the same: a launcher that is dead or gone, or a plane that has fired or flies away, has no route any more
        const DWORD at = Of(p, r.id), unit = Unit(r.id); if (at) r.seen = true; bool off = !unit || (at ? dead(r.id, unit, at) : r.seen);
        if (off) r.hold = false; else if (at) {
            // It has fired what was asked for: it may not go on, until it gets another target.
            const Gun g = GunOf(r.id); if (g.stock && r.taken >= r.quota) { const float* t = (const float*)(g.turret + 0xc0); const float x = t[0] - r.aim[0], y = t[1] - r.aim[1]; if (*(DWORD*)(g.turret + 0x120) != ~0u && x * x + y * y > 4e8f) { r.hold = false; Burst(g, 0); } else if (now - r.last > 2) Wait(g.stock, r.real, r.held, Now()); }
            if (PointsOf(unit)) { const float x = r.aim[0] - *(float*)(at + 0x30), y = r.aim[1] - *(float*)(at + 0x34), q = Root(x * x + y * y) + 1; if (!r.close || q < r.close) r.close = q; off = q > r.close + 250000 || (r.taken && now - r.last > 100); if (off && r.count) { r.quota = r.taken; if (!r.last) r.last = now; } }
        }
        if (off && r.count) { r.count = 0; static int said; if (++said <= 40) Log("route: launcher %08x has none any more, %d of its missiles flew\r\n", r.id, r.taken); }
    }
    for (DWORD i = 0; i < p.count; ++i) {
        const DWORD at = p.at[i], id = at ? *(DWORD*)(at + 8) : 0, unit = at ? Unit(id) : 0; if (!RackUnit(unit) || Player(unit) != me || dead(id, unit, at)) continue; const float x = *(float*)(at + 0x30), y = *(float*)(at + 0x34);
        const DWORD k = Of(c, id); if (g_mines < 64) g_mine[g_mines++] = {{Named2(id), k ? Named2(*(DWORD*)(k + 0x10)) : 0}, x, y, PointsOf(unit), Left(id), false};
        Plans(id, x, y);
    }
    const Arr wait = Idle(PLACE); Entry(p, wait, me); for (DWORD i = 0; i < wait.count; ++i) { // planes that are not on the map yet can be sent out with a route
        const DWORD at = wait.at[i], id = at ? *(DWORD*)(at + 8) : 0, unit = at ? Unit(id) : 0; if (!unit || Of(p, id) || !RackUnit(unit) || !PointsOf(unit) || Player(unit) != me || g_mines >= 64) continue;
        const DWORD k = Both(COMPANY, id); g_mine[g_mines++] = {{Named2(id), k ? Named2(*(DWORD*)(k + 0x10)) : 0}, g_entry[0], g_entry[1], PointsOf(unit), Left(id), !g_entry_how};
        if (g_entry_how) Plans(id, g_entry[0], g_entry[1]);
    }
    if (g_plan.on && g_from_id) { bool in = false; for (int k = 0; k < g_mines; ++k) if (g_mine[k].id[0] == g_from_id || g_mine[k].id[1] == g_from_id) in = true; if (!in) g_plan.on = false; } // the launcher died while its route was planned
    g_hides = 0; const Arr l = Active(LABEL, 0x40); for (auto& a : A) if (a.id && a.planned && !a.live && now - a.seen >= 0 && now - a.seen < 5) { const DWORD t = LabelOf(l, c, a.id); if (t && g_hides < 40) g_hide[g_hides++] = t; }
    for (auto& a : A) if (a.id && (a.planned || a.live) && now - a.seen >= 0 && now - a.seen < 5 && g_shows < 40) {
        const DWORD at = Of(p, a.id), unit = at ? Unit(a.id) : 0; if (!unit || Player(unit) != me) continue; Show s = {}; s.kind = a.which % 4; s.n = 1; memcpy(s.p[0], (const void*)(at + 0x30), 8); if (a.planned) { for (int e = a.next; e < a.way.n; ++e) memcpy(s.p[s.n++], a.way.p[e], 8); memcpy(s.p[s.n++], a.last.p, 8); } else { memcpy(s.p[s.n++], a.now.p, 8); for (int e = 0; e < a.n && s.n < (int)(sizeof s.p / sizeof s.p[0]); ++e) memcpy(s.p[s.n++], a.line[e].p, 8); if (a.n ? a.line[a.n - 1].move : a.now.move) s.open = true; } g_show[g_shows++] = s;
    }
    Reaches(now, me); Barrels(me); LeaveCriticalSection(&g_cs);
}
// Orders of the extension leave through this game function (cdecl; third value: the place). The extension never passes Shift on.
static const DWORD ORDER_FN = 0xb361b0u; static void GroupOrder(DWORD* at);
extern "C" void __cdecl ShiftOrder(DWORD* at) {
    if (g_busy) return; if (g_routes) GroupOrder(at); Attach(at);
    static float place[3]; const float* p = (const float*)at[3]; if (at[0] >= 0x401000u && at[0] < 0x1880000u) return; // the game's own orders have their own Shift
    if (!(GetAsyncKeyState(VK_SHIFT) & 0x8000) || !Rd(at[3], place, 12)) return; (void)p;
    place[0] = Down(place[0] / MARK) * MARK + MARK_X; place[1] = Down(place[1] / MARK) * MARK + MARK_Y; at[3] = (DWORD)place; static int said; if (++said <= 20) Log("order with Shift marked\r\n");
}
__attribute__((naked)) static void OrderStub() { __asm__("pushal\n leal 32(%esp), %eax\n pushl %eax\n call _ShiftOrder\n addl $4, %esp\n popal\n pushl %ebp\n movl %esp, %ebp\n pushl $-1\n pushl $0xb361b5\n ret"); }
static bool TakeOrders() {
    static const BYTE want[6] = {0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68}; BYTE cur[6]; DWORD old; if (!Rd(ORDER_FN, cur, 6) || memcmp(cur, want, 6) || !VirtualProtect((void*)ORDER_FN, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    BYTE put[5] = {0xe9}; *(DWORD*)(put + 1) = (DWORD)&OrderStub - (ORDER_FN + 5); memcpy((void*)ORDER_FN, put, 5); VirtualProtect((void*)ORDER_FN, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)ORDER_FN, 5); return true;
}
// Shot down: a missile that is gone although it was neither at its target nor on the ground bursts where it was. The game's own list of explosions
// (HITS) draws it, with picture and sound (6) and without damage (1). In the air, without a unit that is hit, a missile's explosion is the big
// one with fire ball and flash. Every computer does this in the same step.
static const DWORD HITS = 0x203c328u, HIT_FN = 0xcf81f0u, BURST = 0x40000000u, POP = 0x20000000u, BIG = 0x10000000u, SHIP = 0x08000000u, RING = 0x04000000u, BITE = 0x02000000u, DUST = 0x01000000u, BLAST = 77, LOOK_CALL = 0x9b04bdu, LOOK_FN = 0x9a9040u, POWER_CALL = 0xcfb320u, POWER_FN = 0xcfd160u, SOON_CALL = 0xcdf2ecu, SOON_FN = 0xcff3d0u, HIT_CALL = 0xcff663u, DO_HIT = 0xcf8490u, WHERE_CALL = 0xcfb306u, WHERE_FN = 0xcfd4f0u;
static void Owner(Arc* a) {
    const DWORD u = ((DWORD (__fastcall*)(DWORD*, void*))0xb006d0u)(&a->id, nullptr); if (!u) return; a->owner = *(DWORD*)(u + 0x28); a->team = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0xbb1330u)(*(DWORD*)WORLD, nullptr, *(DWORD*)(u + 0x3c));
}
static void Boom(DWORD hits, DWORD ammo, DWORD team, DWORD owner, const float* at, float delay, DWORD mark, DWORD how) { // how: 2 picture, 4 sound
    DWORD none = ~0u; const DWORD hit = ((DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD, DWORD*, float, DWORD, const float*, const float*, float, DWORD, float, DWORD))HIT_FN)(hits, nullptr, ammo, team, owner, &none, delay, 0, at, at, 1.0f, mark, -1.0f, 0);
    *(DWORD*)(hit + 0x64) = how;
}
// Rocket artillery: an indirect shell (kind 1) with power 40, howitzers and mortars have 200. High explosive gets the blast of a ship where it lands,
// a cluster rocket opens 100 m above the ground. Smoke (no damage) and napalm (damage 1) stay as they are. This runs in the game's list of explosions,
// once for each rocket and in the same step on every computer. The rocket's own explosion, sound and damage are not touched.
static bool __cdecl Rallied(DWORD, const void*, const void*) { return true; } // for each unit: has it calmed down?
#include "destruct.h"
static void __fastcall DoHit(DWORD hits, void* edx, DWORD hit) {
    const DWORD ammo = *(DWORD*)hit, team = *(DWORD*)(hit + 0xc), owner = *(DWORD*)(hit + 0x10), how = *(DWORD*)(hit + 0x64); float at[3]; memcpy(at, (const void*)(hit + 0x2c), 12);
    const bool heavy = ammo && (how & 3) == 3 && *(DWORD*)(ammo + 0xec) == 5 && *(BYTE*)(ammo + 0xf1) && !*(BYTE*)(ammo + 0xf9) && *(float*)(ammo + 0x54) == 300.0f && *(float*)(ammo + 0xac) >= 10; // a heavy high explosive missile that arrives
    if (heavy) *(DWORD*)(hit + 0x64) = how & ~6u; // its damage alone: the game's own big mushroom does not go with the small bangs below, which bring their sounds along
    Struck(ammo, at, how, team, owner);
    ((void (__fastcall*)(DWORD, void*, DWORD))DO_HIT)(hits, edx, hit);
    if (ammo && (how & 3) == 3 && *(DWORD*)(ammo + 0xec) == 5 && *(BYTE*)(ammo + 0xf9)) { // a missile with submunition that arrives: it opens above the target, and its bomblets go off all over the place. One that is shot down never gets here
        static const float RING_[6][2] = {{1, 0}, {0.5f, 0.87f}, {-0.5f, 0.87f}, {-1, 0}, {-0.5f, -0.87f}, {0.5f, -0.87f}}; const float g0 = Ground(at); static int told; if (++told <= 20) Log("cluster missile: arrived, %d above the ground\r\n", (int)(at[2] - g0));
        at[2] = g0 + 7400; Boom(hits, ammo, team, owner, at, 0, POP, 2);
        for (int k = 0; k < 6; ++k) { float b[3] = {at[0] + 8500 * RING_[k][0], at[1] + 8500 * RING_[k][1], 0}; b[2] = Ground(b) + 5200; Boom(hits, ammo, team, owner, b, 0.15f + 0.12f * k, POP, 2); }
        return;
    }
    if (heavy) { // many small bangs all over the place, as with bomblets. Pictures and sounds only, its damage stays its own
        static int told; if (++told <= 20) Log("high explosive missile: arrived\r\n"); const float wide = *(float*)(ammo + 0xa8) > 5000 && *(float*)(ammo + 0xa8) < 40000 ? *(float*)(ammo + 0xa8) : 11000;
        static const float WAY[28][2] = {{0.19f, 0}, {-0.24f, 0.22f}, {0.03f, -0.37f}, {0.26f, 0.34f}, {-0.46f, -0.08f}, {0.41f, -0.26f}, {-0.13f, 0.51f}, {-0.26f, -0.48f}, {0.56f, 0.18f}, {-0.57f, 0.24f}, {0.26f, -0.58f}, {0.22f, 0.62f}, {-0.61f, -0.29f}, {0.69f, -0.2f}, {-0.4f, 0.62f}, {-0.13f, -0.74f}, {0.61f, 0.48f}, {-0.79f, 0.08f}, {0.55f, -0.61f}, {0, 0.83f}, {-0.57f, -0.64f}, {0.85f, 0.15f}, {-0.7f, 0.54f}, {0.17f, -0.89f}, {0.48f, 0.79f}, {-0.91f, -0.24f}, {0.81f, -0.46f}, {-0.28f, 0.92f}}; // from the middle outwards, every fourth with its sound
        for (int k = 0; k < 28; ++k) { float b[3] = {at[0] + wide * WAY[k][0], at[1] + wide * WAY[k][1], 0}; b[2] = Ground(b) + 400; Boom(hits, ammo, team, owner, b, 0.055f * k + 0.04f * (k * 7 % 5), POP | BITE, k % 4 ? 2 : 6); } return;
    }
    if (!ammo || (how & 3) != 3 || *(DWORD*)(ammo + 0xec) != 1 || !*(BYTE*)(ammo + 0xf1) || *(float*)(ammo + 0x54) != 40.0f) return;
    const bool cluster = *(BYTE*)(ammo + 0xf9) != 0; if (!cluster && !(*(float*)(ammo + 0xac) >= 3)) return;
    const float g = Ground(at); at[2] = (at[2] > g ? at[2] : g) + (cluster ? 7400 : 300); static int said; if (++said <= 12) Log("rocket artillery: %s\r\n", cluster ? "cluster" : "high explosive");
    Boom(hits, ammo, team, owner, at, 0, BURST | SHIP | RING, 2); if (cluster) Boom(hits, ammo, team, owner, at, 0, POP, 2);
}
// A building that dies (KillAsBatiment, in this game a supply base) only fades away, the game asks for the explosion of its data (DeathExplosionAmmo) with vehicles and aircraft alone.
// Here it explodes too, if its data names an explosion. In the step in which it dies, the same on every computer: once its damage, once the picture and the sound of a ship that blows up.
static const DWORD KILLED_CALL = 0xc90720u, KILLED_FN = 0xb07ba0u;
static void __fastcall Killed(DWORD body, void* edx, DWORD a, DWORD b, DWORD c) {
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD))KILLED_FN)(body, edx, a, b, c);
    const DWORD kind = *(DWORD*)(body + 4), hits = *(DWORD*)HITS; if (!kind || !hits || !*(BYTE*)(kind + 0x1d)) return;
    const DWORD unit = ((DWORD (__fastcall*)(DWORD, void*))0xb006d0u)(body + 8, nullptr); if (!unit) return;
    const DWORD what = *(DWORD*)(unit + 0x28), place = Of(PLACE, *(DWORD*)(body + 8)); if (!what || !place || (*(DWORD*)what != 0x19a8cc8u && *(DWORD*)what != 0x19a8858u)) return;
    const DWORD ammo = *(DWORD*)(what + 0x48); if (!ammo) return; const DWORD team = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0xbb1330u)(*(DWORD*)WORLD, nullptr, *(DWORD*)(unit + 0x3c)); float at[3]; memcpy(at, (const void*)(place + 0x30), 12);
    Boom(hits, ammo, team, what, at, 0.2f, 0, 1); Boom(hits, ammo, team, what, at, 0.2f, SHIP | BIG, 6); static int said; if (++said <= 10) Log("building: destroyed, explodes\r\n");
}
// A steerable missile is a unit with a price, so one that was shot down stood among the losses after the battle and gave its enemy points. The game counts a dead unit in one place (losses, kills, points of
// the destruction mode); a missile is left out there. The experience of the air defence comes from the damage it does times the price of its target, in another place, and stays.
static const DWORD COUNT_SLOTS[2] = {0x1994448u, 0x19a98c8u}, COUNT_FN = 0xb9b680u, GUIDED_VT = 0x19b9d54u;
static bool Guided(DWORD kind) { const DWORD list = kind ? *(DWORD*)(kind + 0x2c) : 0, n = list ? *(DWORD*)(kind + 0x30) : 0; for (DWORD i = 0; i < n && i < 64; ++i) { const DWORD m = *(DWORD*)(list + 8 * i + 4); if (m && *(DWORD*)m == GUIDED_VT) return true; } return false; }
static void __fastcall Counted(DWORD unit, void* edx, DWORD why) {
    if (Guided(*(DWORD*)(unit + 0xdc))) { static int said; if (++said <= 20) Log("missile: not counted as a loss\r\n"); return; }
    ((void (__fastcall*)(DWORD, void*, DWORD))COUNT_FN)(unit, edx, why);
}
static int __cdecl Where(DWORD hit, DWORD b, DWORD c, DWORD d, DWORD e) { const int w = ((int (__cdecl*)(DWORD, DWORD, DWORD, DWORD, DWORD))WHERE_FN)(hit, b, c, d, e); return *(DWORD*)(hit + 0x50) & (BURST | POP) ? 5 : w; } // 5: in the air
// How big: the game's own size is that of a small missile (some 5 m), nothing to see from a missile that is shot down 2 km above the ground.
static float __cdecl Power(DWORD hit, DWORD b, DWORD c, DWORD d, DWORD e) { const DWORD m = *(DWORD*)(hit + 0x50); if (m & SHIP) return m & BIG ? 25 : 3; /* 25 is the most the effect takes */ if (m & BIG) return 30; if (m & BURST) return 12; if (m & DUST) return 7; if (m & POP) return m & BITE ? 4.5f : 8; return ((float (__cdecl*)(DWORD, DWORD, DWORD, DWORD, DWORD))POWER_FN)(hit, b, c, d, e); }
// A weapon with submunition gets the picture of its impact already when it fires, set to the time of flight (6: picture and sound, no damage). A missile
// may be shot down on the way or fly a route, and it makes its own impact when it arrives: no picture ahead of it.
static void __fastcall Soon(DWORD hit, void* edx, DWORD how) { const DWORD ammo = *(DWORD*)hit; const bool missile = ammo && *(DWORD*)(ammo + 0xec) == 5; static bool said; if (missile && !said) { said = true; Log("missile: no impact picture ahead of it\r\n"); } ((void (__fastcall*)(DWORD, void*, DWORD))SOON_FN)(hit, edx, missile ? 0 : how); }
// The mod brings two effects of its own (source/fx): the explosion of a ship, and the same without wreckage. The game's table of explosions (kind, surface) has no place for them, so
// the entry of a dying ship and its call are copied and the copies start our effect: kind 77 is the whole one, 79 the one for rockets, 78 the dust of a block of houses that goes down. The game's data is not changed.
static DWORD Copy(DWORD from, int bytes) { const DWORD o = (DWORD)VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (o) { memcpy((void*)o, (const void*)from, bytes); *(DWORD*)(o + 4) = 0x20000001; } return o; } // its count of users never reaches zero
static DWORD Branch(DWORD head, int key) { DWORD at = *(DWORD*)(head + 4); while (!*(BYTE*)(at + 0xd)) { const int k = *(int*)(at + 0x10); if (k == key) return *(DWORD*)(at + 0x14); at = *(DWORD*)(at + (k < key ? 8 : 0)); } return 0; }
static DWORD Cell(DWORD table, int kind, int surface) { const DWORD row = Branch(*(DWORD*)(table + 0xc), kind); return row ? Branch(row, surface) : 0; }
static DWORD Blast(DWORD ship, const char* name) { // ship: the table's entry for a ship
    const DWORD call = *(DWORD*)(ship + 0xc), fx = FindObject(name); if (!call || *(DWORD*)call != 0x196e6d8u || !fx || *(DWORD*)fx != 0x1971038u) return 0;
    const DWORD ship2 = Copy(ship, 0x10), call2 = Copy(call, 0x38); if (!ship2 || !call2) return 0; *(DWORD*)(call2 + 0x2c) = fx; *(DWORD*)(ship2 + 0xc) = call2; return ship2;
}
static DWORD __fastcall Look(DWORD table, void* edx, DWORD values) { // which entry of the table is drawn (or heard: there is a second table with sounds)
    const DWORD found = ((DWORD (__fastcall*)(DWORD, void*, DWORD))LOOK_FN)(table, edx, values); if (found) return found;
    const int kind = ((int (__fastcall*)(DWORD, void*, DWORD))0x1494ea0u)(values, nullptr, *(DWORD*)0x201e7ecu); if (kind < BLAST || kind > BLAST + 2) return 0;
    static DWORD mine[3]; static volatile LONG made; const DWORD ship = Cell(table, 11, 1), plain = Cell(table, 7, 5); if (!ship || *(DWORD*)ship != 0x1986630u) return ship ? ship : plain;
    if (InterlockedCompareExchange(&made, 1, 0) == 0) { mine[0] = Blast(ship, "$/GFX/Everything/FX_ZZ_Shipblast"); mine[1] = Blast(ship, "$/GFX/Everything/FX_ZZ_Shipblast_Small"); mine[2] = Blast(ship, "$/GFX/Everything/FX_ZZ_Collapse"); InterlockedExchange(&made, 2); Log("effects: blast %s, small blast %s, collapse %s\r\n", mine[0] ? "ready" : "not in the mod", mine[1] ? "ready" : "not in the mod", mine[2] ? "ready" : "not in the mod: repack"); }
    return made == 2 ? mine[kind == BLAST + 2 ? 1 : kind == BLAST + 1 ? 2 : 0] : 0;
}
static const float EASY = 50000; // an old, slow rocket (Maxspeed below this) is fair game for every weapon with a range against missiles
static bool Falls(DWORD id) { for (const auto& a : A) if (a.id == id) return a.fall; return false; } // any ballistic one, also an old slow rocket
static bool Ballistic(DWORD id) { for (const auto& a : A) if (a.id == id && a.fall) return !(a.top > 0 && a.top < EASY); return false; } // one that only a long missile can catch
static void Bursts(int now) {
    const DWORD hits = *(DWORD*)HITS; const Arr p = Active(PLACE); if (!hits) return;
    for (auto& a : A) {
        if (!a.id || now - a.seen < 0 || now - a.seen > 3) continue; const DWORD at = Of(p, a.id); if (at && *(DWORD*)(at + 8) == a.id) continue;
        const float high = a.at[2] - Ground(a.at);
        // a fast one covers 40000 and more in one step: the last place seen says nothing, the way that was left to its target does
        float left = 1e9f; if (!a.now.move) { const float* to = a.now.p; left = Root((to[0] - a.at[0]) * (to[0] - a.at[0]) + (to[1] - a.at[1]) * (to[1] - a.at[1]) + (to[2] - a.at[2]) * (to[2] - a.at[2])); }
        const bool there = a.d[2] < 0 && !a.dry && left < a.speed * STEP * (a.fall ? 3.5f : 2.5f);
        const bool shot = (a.dry || (!there && !a.home && !(high < 15000 && a.d[2] < -0.3f) && high > 2000)) && a.ammo; static int said; if (++said <= 60) Log("missile %08x is gone, %d high: %s\r\n", a.id, (int)high, a.dry ? "out of fuel, bursts" : there ? "arrived" : shot ? "shot down, bursts" : "its own explosion");
        if (shot) Boom(hits, a.ammo, a.team, a.owner, a.at, 0, a.low ? BURST | SHIP | RING : BURST | BIG | SHIP, 6); // a cruise missile bursts like a rocket, a ballistic one like a ship
        a.id = 0;
    }
}
// Ballistic (fall): one parabola from the tubes to the target. The climb s and the curve k belong together: s = -high / r + k * r / 2, so the way is worked out anew
// in every step from where the missile is, and still ends exactly on the target, also on one that drives. As in a real throw the speed over the ground stays the same on the way up;
// on the way down it falls out of the thin air and gets faster, but never more than 2.2 times the speed of its data.
// Cruise (low): a missile from a plane. It goes down to LOW above the ground, follows the ground and its route there, and dives onto the target from close by.
// A cruise missile that flies high (Redut) climbs to its height, cruises level over all hills and then comes down in one long curve that gets steeper and faster up to the hit. One curve for the whole way down: no level part near the ground, no second bend.
static const float FALL = 1.0f, FASTEST = 2.2f, HIGHEST = 340000, STEEP = 1.6f, SPAN = 900000, LOW = 26000, LOOK = 26000;
static float Scale(const Arc* a) { return a->way.n || a->reach > SPAN ? 1.0f : a->reach < 0.3f * SPAN ? 0.3f : a->reach / SPAN; }
static bool Better(float top) { return top > 80000; } // the improved one (3M44) is known by its speed
static float Dip(const Arc* a) { if (a->level > 0) return 520000.0f * Scale(a); float d = a->speed * STEP * 12; if (d < 130000) d = 130000; return d > 240000 ? 240000 : d; } // where the last part begins
static float Dash(const Arc* a, float r, float top) { // how much faster than in cruise
    const float all = a->from > 0 ? a->from : 1; if (!(a->from > 0)) return 1; float t = 1 - r / all; if (t < 0) t = 0; if (t > 1) t = 1; return 1 + t * (a->level > 0 ? Better(top) ? 1.8f : 1.4f : 0.3f);
}
// A rocket without guidance (Luna and its kind) is known by its wide spread. It leaves at 35 degrees and flies a flatter arc, a guided missile at 50.
static const float LAUNCH_ROCKET = 0.7f, ANGLE_ROCKET = 0.611f; static bool Unguided(DWORD ammo) { float far_ = 0; return ammo && Rd(ammo + 0xa0, &far_, 4) && far_ > 2000 && far_ < 200000; }
static void Straight(Arc* a, const float* p, bool fresh, const float* nose, float top) {
    const float* to = a->now.p; const bool move = a->now.move; float x = to[0] - p[0], y = to[1] - p[1], *d = a->d; const float r = Root(x * x + y * y), high = p[2] - to[2] + (move ? 104000 : 0); if (r > 1) { x /= r; y /= r; } else { x = d[0]; y = d[1]; }
    if (fresh) {
        const float n = Root(nose[0] * nose[0] + nose[1] * nose[1]); const bool truck = p[2] - Ground(p) < 20000; a->speed = a->low && !truck ? top * 0.5f : top * (a->low ? 0.15f : 0.05f); if (a->low && n > 0.5f && n < 1.1f) { d[0] = nose[0] / n; d[1] = nose[1] / n; } else { d[0] = x; d[1] = y; } const bool rocket = a->fall && Unguided(a->ammo); d[2] = a->low && !truck ? -0.1f : rocket ? LAUNCH_ROCKET : LAUNCH;
        float peak = r * (rocket ? LAUNCH_ROCKET / 4 : 0.4f); /* a parabola begins with four times its height over its length */ if (peak > HIGHEST) peak = HIGHEST; a->curve = r > 1000 ? 8 * peak / (r * r) : 0; a->up = true; a->reach = r; { const float g0 = Ground(p), g1 = Ground(to); a->base = g0 > g1 ? g0 : g1; }
        static int said; if (++said <= 60) Log("arc: missile %08x %s, %d away, %d high\r\n", a->id, a->fall ? "ballistic" : "cruise", (int)r, a->fall ? (int)peak : (int)(a->level > 0 ? a->level : LOW)); a->from = 0;
    }
    float flat = Root(d[0] * d[0] + d[1] * d[1]); if (flat < 0.02f) flat = 0.02f; const float hx = d[0] / flat, hy = d[1] / flat, was = d[2] / flat; float c = hx * x + hy * y, q = hx * y - hy * x; const float along = c;
    if (a->low && !a->planned && !move && along < 0.7f) { const float round = a->speed * STEP / 0.12f, side = q < 0 ? -round : round, u = r * q - side, v = r * c; if (u * u + v * v < round * round * 1.1f) a->away = true; if (r > 2.7f * round) a->away = false; if (a->away) { c = 1; q = 0; } } else a->away = false; /* too close to turn onto it: on, straight ahead, and round from farther away */
    Limit(c, q, a->fall ? 0.2f : 0.12f);
    const float gx = hx * c - hy * q, gy = hy * c + hx * q; float s;
    if (a->fall) { s = r > 1 ? -high / r + a->curve * r / 2 : -20; if (along < 0.7f && s < 0.6f) s = 0.6f; if (s > STEEP) s = STEEP; if (s > was + 0.1f && was > 0) s = was + 0.1f; }
    else if (!move && along > 0.7f && r < (a->from > 0 ? a->from * 1.1f : Dip(a))) { // the last part: a cubic from the height and the climb it has now down to the target
        if (!(a->from > 0)) { a->from = r > 1 ? r : 1; a->dip = high; a->slope = was; } const float step = a->speed * STEP;
        if (r < step * 1.5f || a->dip < 4000) s = r > 1 ? -high / r : -20; // there, or a target that lies higher than the missile flies
        else {
            float end = -1.9f * a->dip / a->from; if (end > -0.3f) end = -0.3f; if (end < -1.5f) end = -1.5f; const float x = 1 - (r - step) / a->from, q2 = x * x, q3 = q2 * x;
            s = (a->dip * (2 * q3 - 3 * q2 + 1) + a->from * (a->slope * (q3 - 2 * q2 + x) + end * (q3 - q2)) - high) / step; if (s > was + 0.25f) s = was + 0.25f; if (s < was - 0.25f) s = was - 0.25f;
        }
    }
    else {
        a->from = 0; const float look = a->speed * 0.65f > LOOK ? a->speed * 0.65f : LOOK, ahead[3] = {p[0] + gx * look, p[1] + gy * look, 0}, half[3] = {p[0] + gx * look / 2, p[1] + gy * look / 2, 0}; const float g0 = Ground(p), gh = Ground(half), ga = Ground(ahead), g1 = gh > ga ? gh : ga; /* a fast one looks farther */ const bool above = a->level > 0; float to_go = above ? a->base + a->level * Scale(a) : (g1 > g0 ? g1 : g0) + LOW; if (above && to_go < g1 + LOW) to_go = g1 + LOW; // a high one does not follow the hills
        s = (to_go - p[2]) / (above ? 110000.0f : 40000.0f); if (s < -0.7f) s = -0.7f; if (s > 0.9f) s = 0.9f; const float bend = above ? 0.1f : 0.12f; if (s > was + bend) s = was + bend; if (s < was - bend) s = was - bend;
    }
    const float n = 1 / Root(1 + s * s); d[0] = gx * n; d[1] = gy * n; d[2] = s * n;
    const float drop = a->fall && s < 0 ? (s > -STEEP ? -s : STEEP) : 0, fast = FALL * (1 + 0.4f * drop) / (n < 0.3f ? 0.3f : n), limit = a->fall ? top * (fast > FASTEST ? FASTEST : fast) : top * Dash(a, move || along < 0.7f ? 1e9f : r, top), more = top * 0.02f + a->speed * 0.14f; float room = limit;
    if (a->low && (move || r > 40000)) { const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); for (const auto& t : A) if (t.id && &t != a && t.low && now - t.seen >= 0 && now - t.seen < 3) { // where both were a step ago: which of them is worked out first in a step differs from computer to computer
        const float *q = t.seen == now ? t.was : t.at, u = q[0] - p[0], v = q[1] - p[1]; const bool first = t.born != a->born ? t.born < a->born : q[0] != p[0] ? q[0] < p[0] : q[1] < p[1]; if (first && u * u + v * v < 16000.0f * 16000.0f) room = top * 0.65f; } } // two in one place: the later one drops back
    if (room < limit) { a->speed = a->speed - top * 0.1f > room ? a->speed - top * 0.1f : room; return; }
    a->speed = a->speed + more < limit ? a->speed + more : limit;
}
static void RoutesNew();
static bool Fly(DWORD h) { // true: the place for this step is set
    RoutesNew();
    const DWORD id = *(DWORD*)(h + 8), state = *(DWORD*)(h + 0x160); if (state > 3 && state != 5) return false;
    const DWORD m = Of(Active(0x188, 0x40), id), at = Of(PLACE, id); if (!m || !at || *(DWORD*)m != MISSILE_VT || *(DWORD*)(m + 0xa8) != h || *(BYTE*)(m + 0x4c) || !Of(COMPANY, id)) return false;
    const int now = *(int*)(*(DWORD*)CLOCK + 0xd0); const float *p = (const float*)(h + 0x4c); const float top = *(float*)(h + 0x130); if (!(top > 1000 && top < 1e6f)) return false;
    Arc* a = nullptr; for (auto& t : A) if (t.id == id && now - t.seen >= 0 && now - t.seen < 10) a = &t; const bool fresh = !a;
    if (!a) { for (auto& t : A) if (!a && (!t.id || now - t.seen > 100 || now < t.seen)) a = &t; if (!a) return false; *a = {}; a->id = id; a->born = now; a->speed = top * 0.03f; a->planned = Board(a, p); a->ammo = *(DWORD*)(m + 0x14); Owner(a); }
    const int age = now - a->born; float turn = a->now.move || age < 175 ? TURN : TURN * (1 + (age - 175) * 0.02f); // after 35 seconds it may turn harder, so it never circles for long
    if (a->planned && !a->up && p[2] - Ground(p) > TOP) a->up = true; const bool agile = a->planned && a->up && !a->steep; if (agile) { const float hard = a->speed > top ? AGILE * top / a->speed : AGILE; if (hard > turn) turn = hard; } // heavy at the start and in the dive, nimble in between
    if (fresh) { a->first[0] = *(float*)(m + 0x28); a->first[1] = *(float*)(m + 0x2c); a->first_unit = *(DWORD*)(m + 0x1c); }
    float* d = a->d; if (a->live && !fresh) Burn(a, m, p, false); if (a->planned && !fresh && a->live) Taken(a, m); if (a->dry) a->fresh = false; else if (a->planned) { Follow(a, m, p, fresh, top); if (fresh && a->live) Burn(a, m, p, true); } else if (fresh) Next(a, m, 1e9f, 1, top, true); else { const float u = a->now.p[0] - p[0], v = a->now.p[1] - p[1], q = Root(u * u + v * v); a->fresh = Next(a, m, q, u * d[0] + v * d[1], top, false); }
    if (a->fall || a->low) {
        a->top = top; Straight(a, p, fresh, (const float*)(h + 0x1a0), top); const float u = a->now.p[0] - p[0], v = a->now.p[1] - p[1], w = a->now.p[2] - p[2], D = Root(u * u + v * v + w * w); float go = a->speed * STEP; if (!a->now.move && go > D) { go = D + 1500; if (D > 1) { a->d[0] = u / D; a->d[1] = v / D; a->d[2] = w / D; } }
        float *set = (float*)(h + 0x188), *nose = (float*)(h + 0x1a0); for (int i = 0; i < 3; ++i) { set[i] = p[i] + a->d[i] * go; nose[i] = a->d[i]; if (i < 2) a->was[i] = a->at[i]; a->at[i] = set[i]; } a->seen = now; a->home = !a->now.move && D < go * 1.5f + 3000;
        *(float*)(h + 0x1d8) = a->speed; *(float*)(h + 0x1e0) = 0; return true;
    }
    const float* to = a->now.p; const bool move = a->now.move; float x = to[0] - p[0], y = to[1] - p[1]; const float r = Root(x * x + y * y), high = p[2] - Ground(to), D = Root(r * r + high * high) + 1; if (r > 1) { x /= r; y /= r; } else { x = d[0]; y = d[1]; }
    if (fresh) { const float n = 1 / Root(1 + LAUNCH * LAUNCH); d[0] = x * n; d[1] = y * n; d[2] = LAUNCH * n; } // as the launcher's tubes point
    if (fresh || a->fresh) { // a new goal: how steep to climb. One that is given in flight only makes it climb if it is low
        float peak = fresh ? CRUISE : r * 0.3f; if (peak > CRUISE) peak = CRUISE; a->want = r > 1 && peak > high ? 4 * (peak - high) / r : 0; if (a->want > LAUNCH) a->want = LAUNCH;
        a->boost = fresh || (a->want > 0.2f && high < 0.5f * peak);
        static int said; if (++said <= 60) Log("arc: missile %08x %s, %d more in line, %d away, %d above it, climb %d%%\r\n", id, fresh ? "launched" : move ? "sent to a place" : "sent to attack", a->n, (int)r, (int)high, (int)(a->want * 100));
    }
    a->seen = now;
    float flat = Root(d[0] * d[0] + d[1] * d[1]); if (flat < 0.02f) flat = 0.02f; float s = d[2] / flat, hx = d[0] / flat, hy = d[1] / flat; const float along = hx * x + hy * y;
    const float ahead = (d[0] * x * r + d[1] * y * r - d[2] * high) / D, off = Root(ahead * ahead < 1 ? 1 - ahead * ahead : 0), round = off > 0.001f ? D / (2 * off) : 1e9f; // radius of the curve that leads to the target from here
    const float way = a->speed * STEP; bool dive = false; float gx = x, gy = y;
    if (a->speed < top * 0.2f && age < 100) { gx = hx; gy = hy; s = d[2] / flat; } // still slow after the launch: straight on
    else if (move) { // cruise: level at the full height, around the place when it is there
        const float circle = 1.5f * top * STEP / TURN; float in = (r - circle) / circle; if (in > 1 || a->n) in = 1; if (in < -1) in = -1;
        const float out = Root(1 - in * in), way_round = hx * -y + hy * x < 0 ? -1.0f : 1.0f; gx = x * in - y * way_round * out; gy = y * in + x * way_round * out;
        const float to_go = Ground(p) + CRUISE - p[2]; s = to_go / 60000; if (s > LAUNCH) s = LAUNCH; if (s < -0.3f) s = -0.3f; a->boost = false;
    }
    else if (a->planned && a->up && high > r * 0.8f && high > 20000) { s = r > 1 ? -high / r : -20; dive = true; } // almost below it: tip over and turn on the way down. Turning first would only lead round and round it
    else if (round < way / turn * 1.05f && !(ahead > 0.9f && D < 6 * way)) { gx = hx; gy = hy; a->boost = false; s = p[2] - Ground(p) < 30000 ? 0.25f : 0; } // too near to turn onto it: on, level
    else if (along < 0.5f) s = p[2] - Ground(p) < 30000 ? 0.25f : 0; // turn first
    else if (a->boost) { s += a->want > s ? 0.1f : -0.1f; if ((s - a->want) * (d[2] / flat - a->want) <= 0) { s = a->want; a->boost = false; } }
    else if ((s < -0.35f && ahead > 0.85f) || r < 3 * way) { s = r > 1 ? -high / r : -20; dive = true; } // straight at it
    else if (high + s * r < 0) s = -high / r;
    else { const float k = 2 * (high + s * r) / (r * r) * way * flat; s -= k > 0.3f ? 0.3f : k; }
    // heading and climb turn one by one (a missile that has to go back flies a level curve, it never loops over the top)
    float g[3], cy = hx * gx + hy * gy, sy = hx * gy - hy * gx, n = 1 / Root(1 + s * s); const float up = d[2], fwd = Root(d[0] * d[0] + d[1] * d[1]);
    { const float gently = agile ? 0.06f : 0.008f; if (turn > a->bend + gently) turn = a->bend + gently; } // a turn begins gradually
    const bool straight = a->planned && a->up && dive; // nose and target almost below each other: compass and climb angle say little there, so turn the shortest way
    Limit(cy, sy, turn); float cp = fwd * n + up * s * n, sp = fwd * s * n - up * n; const float full = cy < cp ? cy : cp; Limit(cp, sp, turn);
    const float f = fwd * cp - up * sp; g[2] = up * cp + fwd * sp; g[0] = (hx * cy - hy * sy) * f; g[1] = (hy * cy + hx * sy) * f; n = 1 / Root(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]); for (float& v : g) v *= n;
    if (straight) {
        const float t[3] = {x * r / D, y * r / D, -high / D}, most = 1 - turn * turn / 2, side = Root(1 - most * most);
        for (int i = 0; i < 3; ++i) g[i] = ahead >= most || off < 0.001f ? t[i] : d[i] * most + (t[i] - d[i] * ahead) / off * side; n = 1 / Root(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]); for (float& v : g) v *= n;
    }
    const float c = straight ? ahead : full;
    { const float turned = Root(2 * (1 - (c < 1 ? c : 1))); a->bend = turned < turn ? turned : turn; }
    a->steep = a->planned && dive && (ahead > 0.998f || (a->steep && ahead > 0.7f));
    // speed: slower in a tight turn, normal on the arc, and more and more in the dive as long as it can still follow its line
    float limit = c < 0.94f ? top * 0.7f : top, more = top * 0.008f + a->speed * 0.05f; if (dive && c > 0.99f) { limit = top * DIVE; more = top * 0.55f; if (round < (a->speed + more) * STEP / turn) limit = a->speed; }
    a->speed = a->speed + more < limit ? a->speed + more : a->speed - more > limit ? a->speed - more : limit;
    float go = a->speed * STEP; if (dive && go > D + 1500) go = D + 1500; float *set = (float*)(h + 0x188), *nose = (float*)(h + 0x1a0); for (int i = 0; i < 3; ++i) { d[i] = g[i]; set[i] = p[i] + g[i] * go; nose[i] = g[i]; if (i < 2) a->was[i] = a->at[i]; a->at[i] = set[i]; }
    a->home = !move && D < go * 1.5f + 3000; // it arrives now: what comes next is its own explosion
    *(float*)(h + 0x1d8) = a->speed; *(float*)(h + 0x1e0) = 0; return true;
}
static void __fastcall Move(DWORD h, void* edx, DWORD x, DWORD y) {
    typedef void (__fastcall *MoveFn)(DWORD, void*, DWORD, DWORD); if (!Fly(h)) { ((MoveFn)g_move)(h, edx, x, y); return; }
    const DWORD was = *(DWORD*)(h + 0x160); *(DWORD*)(h + 0x160) = 6; ((MoveFn)MOVE_FN)(h, edx, x, y); if (*(DWORD*)(h + 0x160) == 6) *(DWORD*)(h + 0x160) = was > 1 ? 1 : was;
}
static void TakeMove() { // after the extension, which puts its own function there first
    static int said; const DWORD now = *(DWORD*)MOVE_SLOT; if (now == (DWORD)&Move) return; DWORD old; if (!VirtualProtect((void*)MOVE_SLOT, 4, PAGE_READWRITE, &old)) return;
    g_move = now; *(volatile DWORD*)MOVE_SLOT = (DWORD)&Move; VirtualProtect((void*)MOVE_SLOT, 4, old, &old); if (++said <= 5) Log("arc: on, %s\r\n", now == MOVE_FN ? "game's own mover before" : "extension's mover before");
}
// What kind of target is a unit? The game works it out in every step from the unit's flags: plane (101), low flight (98), near the ground (99), missile
// (109), in this order. A missile that is a real unit gets the low flight flag too, so it counted as a helicopter and the range against missiles
// (PorteeMaximaleProjectile) was never used. The missile flag now comes first. The game's own missiles have only this one: nothing changes for them.
static const DWORD KIND_CALL = 0xb54edcu, KIND_FN = 0xb9d2c0u, FLAGS_FN = 0xa94230u;
static bool Call(DWORD at, DWORD want, void* hook, DWORD* was);
static int Right(DWORD* id, int kind) {
    if (kind < 3 && InChute(*id)) return 4; /* under a parachute: a target for everything that reaches helicopters */ if (kind < 3 || kind > 5) return kind; const DWORD* flags = ((const DWORD* (__cdecl*)(DWORD*))FLAGS_FN)(id);
    if (flags && (flags[3] & 0x2000)) { static int said; if (++said <= 5) Log("target kind: missile %08x counted as kind %d, now as a missile\r\n", *id, kind); return 6; }
    if (kind == 5 && IsDrone(*id)) return 4;
    return kind != 5 && CargoFlies(*id) ? 5 : kind; // C-130 and An-12 are helicopters for the game: in the air they are planes for all weapons
}
static int __cdecl Kind(DWORD* id) {
    return Right(id, ((int (__cdecl*)(DWORD*))KIND_FN)(id));
}
static int __fastcall UnitKind(DWORD self, void* edx, DWORD* id) { return Right(id, ((int (__fastcall*)(DWORD, void*, DWORD*))0xba1040u)(self, edx, id)); } // the game has the same function a second time
static void __fastcall SetKind(DWORD place, void* edx, const int* kind) { const int k = Right((DWORD*)(place + 8), *kind); ((void (__fastcall*)(DWORD, void*, const int*))0xb53a90u)(place, edx, &k); } // every change of height ends here
// A missile that is a unit has to be detected before anybody may shoot at it, unlike the game's own missiles. This is where a weapon asks for that.
// Which weapon may shoot at which missile? A ballistic missile (fall) falls far too fast for a gun or a short missile: only missiles with MISSILES_ONLY or more range
// against missiles (PorteeMaximaleProjectile) get a chance. Cruise missiles and slow old rockets (Maxspeed below EASY) are fair game for every weapon that has such a range, also the radar guns.
static bool Ballistic(DWORD id);
// Long(): the missiles that may try it. Air defence with several missiles per salvo from 2200 m on (286000). Planes (one missile per salvo) no longer since 0.98: they shot down too many. PorteeMaximaleProjectile is at +0x84 (+0x88 is the
// smallest range: up to 0.89 this was mixed up, and nobody could shoot at a ballistic missile). A ballistic missile is in reach for two or three seconds only, so against it their range is REACH times as long,
// and a hit is at least as likely as SURE. Other missiles: range and chance as in the mod's data.
static const float LONG_ARM = 280000, REACH = 1.5f, SURE = 0.65f;
extern "C" bool __cdecl Long(DWORD ammo) { return ammo && *(DWORD*)(ammo + 0xec) == 5 && !*(BYTE*)(ammo + 0xf1) && *(DWORD*)(ammo + 0xdc) > 1 && *(float*)(ammo + 0x84) >= LONG_ARM; }
// Optic(): air defence on the ground without radar (Guidance, +0x108, is not 1). Its range against missiles is the same number as its range against helicopters (PorteeMaximaleTBA, +0x74): that is how the mod's data marks it.
// It may shoot at cruise missiles only, never at anything ballistic, and hits at most with its own accuracy less LESS, but at least with LEAST.
static const float LESS = 0.2f, LEAST = 0.1f;
static bool Optic(DWORD ammo) { const float r = ammo ? *(float*)(ammo + 0x84) : 0; return r > 0 && *(DWORD*)(ammo + 0x108) != 1 && r == *(float*)(ammo + 0x74); }
extern "C" float __cdecl RangeOfLong(DWORD ammo) { const float r = *(float*)(ammo + 0x84); return Long(ammo) ? r * REACH : r; }
// The two places where the game reads the range against missiles (kind 6): cases of a table. First: ecx ammunition. Second: esi ammunition, the function has saved esi.
__attribute__((naked)) static void RangeStub() { __asm__("pushl %ecx\n call _RangeOfLong\n addl $4, %esp\n ret $4"); }
__attribute__((naked)) static void RangeStub2() { __asm__("pushl %esi\n call _RangeOfLong\n addl $4, %esp\n popl %esi\n ret $4"); }
static const DWORD ROLL_SLOT = 0x19b4834u, ROLL_FN = 0xc8f700u; // how likely is a hit: out[1], and out[2] for a critical one
static void __fastcall Roll(DWORD rule, void* edx, DWORD ammo, DWORD shooter, DWORD target, float far_, float* out) {
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD, float, float*))ROLL_FN)(rule, edx, ammo, shooter, target, far_, out); if (!target || !out) return;
    if (Optic(ammo)) { const DWORD* flags = ((const DWORD* (__cdecl*)(DWORD*))FLAGS_FN)((DWORD*)(target + 0x60)); if (!flags || !(flags[3] & 0x2000)) return;
        float most = *(float*)(rule + 0xc) - LESS; if (most < LEAST) most = LEAST; const float had = out[1]; if (out[1] > most) out[1] = most; if (out[2] > out[1]) out[2] = out[1]; static int told; if (++told <= 60) Log("no radar: missile %08x, %d away, hit %d%%, was %d%%\r\n", *(DWORD*)(target + 0x60), (int)far_, (int)(out[1] * 100 + 0.5f), (int)(had * 100 + 0.5f)); return; }
    if (!Long(ammo) || !Ballistic(*(DWORD*)(target + 0x60))) return;
    const float was = out[1], least = SURE; if (out[1] < least) out[1] = least; static int said; if (++said <= 60) Log("interception: missile %08x, %d away, hit %d%%, was %d%%\r\n", *(DWORD*)(target + 0x60), (int)far_, (int)(out[1] * 100), (int)(was * 100));
}
static bool Case(DWORD at, DWORD want, void* to) { DWORD v, old; if (!Rd(at, &v, 4) || v != want || !VirtualProtect((void*)at, 4, PAGE_EXECUTE_READWRITE, &old)) return false; *(volatile DWORD*)at = (DWORD)to; VirtualProtect((void*)at, 4, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, 4); return true; }
static void Farther() { const bool a = Case(0xc2baa8u + 20, 0xc2ba8du, (void*)&RangeStub), b = Case(0xc2bb48u + 20, 0xc2bb06u, (void*)&RangeStub2), c = Swap(ROLL_SLOT, ROLL_FN, (void*)&Roll, "hits on missiles"); Log("interception: range %d %d, chance %d\r\n", a, b, c); }
extern "C" int __cdecl DetectedBy(DWORD state, DWORD team, DWORD ammo, DWORD turret, DWORD frame) {
    const int level = ((int (__fastcall*)(DWORD, void*, DWORD))0xba5810u)(state, nullptr, team); const DWORD unit = *(DWORD*)(state + 0x10); if (!unit) return level; const DWORD* flags = ((const DWORD* (__cdecl*)(DWORD*))FLAGS_FN)((DWORD*)(unit + 0x20));
    if (flags && (flags[3] & 0x2000)) { static int said, was = -1; if (level != was && ++said <= 40) { was = level; Log("interception: a weapon of side %d aims at missile %08x, detected %d\r\n", team, *(DWORD*)(unit + 0x20), level); }
        if (ammo && *(DWORD*)(ammo + 0x108) != 1 && Falls(*(DWORD*)(unit + 0x20))) return 0; const bool long_ = Long(ammo); if (Ballistic(*(DWORD*)(unit + 0x20))) { if (!long_) return 0; }
        else if (long_) { const DWORD at = *(DWORD*)(frame - 0x74); if (at) { const float *q = (const float*)(at + 0x30), *t = (const float*)(turret + 0xc0), x = t[0] - q[0], y = t[1] - q[1], z = t[2] - q[2], r = *(float*)(ammo + 0x84); if (x * x + y * y + z * z > r * r) return 0; } } } return level; // the longer range is only for ballistic ones
}
// ecx: state, on the stack: team, edi: the ammunition of the weapon that asks, esi: its turret (target at +0xc0), ebp: the frame of the function, -0x74 the place of the shooter (checked at 0xd89351 .. 0xd895c2)
__attribute__((naked)) static void DetectedStub() { __asm__("movl 4(%esp), %eax\n pushl %ebp\n pushl %esi\n pushl %edi\n pushl %eax\n pushl %ecx\n call _DetectedBy\n addl $20, %esp\n ret $4"); }
// The guns of the air defence take half the time to aim when the target is a missile. 0xd89cf0 answers when a weapon (+0x80 of the turret) is ready that starts to aim now; the target stands at +0xb8.
static const DWORD AIM_CALL = 0xd8dd58u, AIM_FN = 0xd89cf0u;
static float __fastcall Aims(DWORD turret, void* edx, DWORD weapon) {
    const float ready = ((float (__fastcall*)(DWORD, void*, DWORD))AIM_FN)(turret, edx, weapon); const DWORD unit = *(DWORD*)(turret + 0xb8), ammo = weapon ? ((DWORD (__fastcall*)(DWORD))0x629650u)(weapon) : 0; if (!unit || !ammo || *(DWORD*)(ammo + 0xec) == 5 || !(*(float*)(ammo + 0x84) > 0)) return ready;
    const DWORD* flags = ((const DWORD* (__cdecl*)(DWORD*))FLAGS_FN)((DWORD*)(unit + 0x20)); if (!flags || !(flags[3] & 0x2000)) return ready; const float now = ((float (__fastcall*)(DWORD))0xbb04d0u)(*(DWORD*)0x201d31cu); return ready > now ? now + (ready - now) * 0.5f : ready;
}
static bool Kinds() {
    static const DWORD SET[7] = {0xa73711u, 0xba01cfu, 0xba02bfu, 0xba03afu, 0xba04ccu, 0xba055fu, 0xc6f821u}, SLOT[2] = {0x19a988cu + 88, 0x199440cu + 88}; DWORD v;
    for (DWORD c : SET) if (!Call(c, 0xb53a90u, nullptr, nullptr)) return false; for (DWORD c : SLOT) if (!Rd(c, &v, 4) || v != 0xba1040u) return false; if (!Call(KIND_CALL, KIND_FN, (void*)&Kind, nullptr)) return false;
    for (DWORD c : SET) Call(c, 0xb53a90u, (void*)&SetKind, nullptr); for (DWORD c : SLOT) Swap(c, 0xba1040u, (void*)&UnitKind, "target kinds"); if (Call(0xd895a7u, 0xba5810u, (void*)&DetectedStub, nullptr)) Farther(); Log("guns aim faster at missiles: %s\r\n", Call(AIM_CALL, AIM_FN, (void*)&Aims, nullptr) ? "on" : "off"); return true;
}
// The launcher. The game points a missile launcher straight at its target, so the tubes of one that shoots such an arc stayed flat.
// For indirect missile ammunition (ProjectileType 5 with TirIndirect) they go up to the launch angle; the game's own turret code turns them.
static const DWORD PITCH_CALL = 0xdab99eu, PITCH_FN = 0xdab1c0u, AMMO_FN = 0x629650u;
static bool __fastcall Pitch(DWORD turret, void*, float time, float angle, DWORD x) {
    const DWORD gun = *(DWORD*)(turret + 0x80) ? *(DWORD*)(turret + 0x80) : *(DWORD*)(turret + 0x20), ammo = gun ? ((DWORD (__fastcall*)(DWORD))AMMO_FN)(gun) : 0;
    if (ammo && *(DWORD*)(ammo + 0xec) == 5 && *(BYTE*)(ammo + 0xf1)) angle = Unguided(ammo) ? ANGLE_ROCKET : 0.876f; // atan(LAUNCH)
    return ((bool (__fastcall*)(DWORD, void*, float, float, DWORD))PITCH_FN)(turret, nullptr, time, angle, x);
}
// Which explosion? A missile never got the cluster one, even with ammunition that is marked as submunition (IsSubAmmunition).
static const DWORD BANG_CALLS[2] = {0xcf8cbdu, 0xcfb267u}, BANG_FN = 0xcfd3b0u;
static int __cdecl Bang(DWORD hit) {
    if (*(DWORD*)(hit + 0x50) & SHIP) return *(DWORD*)(hit + 0x50) & RING ? BLAST + 2 : BLAST; if (*(DWORD*)(hit + 0x50) & BURST) return 7; if (*(DWORD*)(hit + 0x50) & DUST) return *(DWORD*)(hit + 0x50) & BITE ? BLAST + 1 : 3; /* a howitzer shell: earth and dust */ if (*(DWORD*)(hit + 0x50) & POP) return 4; const DWORD ammo = *(DWORD*)hit; const int kind = ((int (__cdecl*)(DWORD))BANG_FN)(hit); return kind >= 5 && kind <= 7 && *(DWORD*)(ammo + 0xec) == 5 && *(BYTE*)(ammo + 0xf9) ? 4 : kind;
}
static void __fastcall MissileStep(DWORD m, void* edx) {
    TakeMove();
    const DWORD h = *(DWORD*)(m + 0xa8); const bool ours = *(DWORD*)m == MISSILE_VT && h && *(DWORD*)h == MOVER_VT; DWORD was = 0, keep[3] = {}; if (ours) { was = *(DWORD*)(h + 0x160); memcpy(keep, (const void*)(h + 0x1bc), 12); }
    ((void (__fastcall*)(DWORD, void*))FLIGHT_FN)(m, edx); if (!ours || was > 1 || *(DWORD*)(h + 0x160) != 3) return;
    const DWORD id = *(DWORD*)(m + 8), at = Of(Active(PLACE), id); if (!at || !Of(Active(COMPANY), id)) return;
    const float *q = (const float*)(at + 0x30), *f = (const float*)(at + 0x70); const float high = q[2] - Ground(q), down = *(float*)(h + 0x1a8); const bool dive = down < -0.3f && high < 15000;
    if (!dive) { *(DWORD*)(h + 0x160) = was; memcpy((void*)(h + 0x1bc), keep, 12); }
    static int said; if (++said <= 60) Log("missile %08x given up by the game in state %d, %s: high %d, nose %d %d %d, way %d %d %d, target %08x\r\n", id, was, dive ? "left alone, end of the dive" : "kept", (int)high, (int)(f[0] * 100), (int)(f[1] * 100), (int)(f[2] * 100), (int)(*(float*)(h + 0x1a0) * 100), (int)(*(float*)(h + 0x1a4) * 100), (int)(down * 100), *(DWORD*)(m + 0x1c));
}

// --- weather and fire. Pictures only.
static DWORD Dice() { const Arr p = Active(PLACE); DWORD h = 5381; const DWORD c = *(DWORD*)CLOCK, m = c ? *(DWORD*)(c + 0x38) : 0; if (!m || ((int (__fastcall*)(DWORD, void*))0xaa21c0u)(m, nullptr) != 2) return h; /* deployment: a computer does not have the units of the others where they will be */ for (DWORD i = 0; i < p.count; ++i) if (p.at[i] && !Ghost(*(DWORD*)(p.at[i] + 8))) { const DWORD* v = (const DWORD*)(p.at[i] + 0x30); DWORD q = (v[0] * 2654435761u) ^ (v[1] * 40503u); q ^= q >> 15; h += q * 0x2c1b3c6du; } return h; } // a sum: the order of the units is another one on every computer
// For the search of a desync: every five seconds the places of all units, by their number in the network, go into wgrd_sync.bin next to the game. The files of two players show the step and the unit where their battles part.
// Since 0.95 also in every step: STEP {step, units, sum of the places, sum of the damage}, and what happened: BORN {number, kind, x, y}, HURT {number, damage, step, malus}, GONE {number, step}. So the files show the first shot that differs.
static void Record(int now) {
    static HANDLE f = INVALID_HANDLE_VALUE; static bool tried; static int battle, written; static struct { DWORD name; float x, y; } v[1024]; static struct { DWORD name, id; float hurt; int malus, seen; } was[4096]; const int b = Battle(); DWORD done;
    if (!tried) { tried = true; wchar_t p[MAX_PATH], q[MAX_PATH]; if (Beside(L"wgrd_sync.bin", p) && Beside(L"wgrd_sync.previous.bin", q)) { MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING); f = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr); } }
    if (f == INVALID_HANDLE_VALUE || written > 60000000) return; if (b != battle) { battle = b; memset(was, 0, sizeof was); const DWORD h[4] = {0x434e5953, 0, (DWORD)b, (DWORD)now}; WriteFile(f, h, sizeof h, &done, nullptr); }
    const Arr p = Active(PLACE), hp = Active(0x38), xp = Active(EXPERIENCE); static DWORD out[8192]; DWORD o = 5, n = 0, sum = 0, harm = 0, units = 0; auto put = [&](DWORD tag, DWORD a, DWORD q, DWORD c, DWORD d) { if (o + 5 <= 8192) { out[o++] = tag; out[o++] = a; out[o++] = q; out[o++] = c; out[o++] = d; } };
    for (DWORD i = 0; i < p.count; ++i) if (p.at[i]) {
        const DWORD id = *(DWORD*)(p.at[i] + 8), name = Named2(id); if (now % 25 == 0 && n < 1024) { v[n].name = name; memcpy(&v[n++].x, (const void*)(p.at[i] + 0x30), 8); } if (name < 0xc0000000u) continue;
        const DWORD *at = (const DWORD*)(p.at[i] + 0x30), h = Of(hp, id), e = Of(xp, id), u = Unit(id), kind = u ? *(DWORD*)(u + 0xdc) : 0; const float hurt = h ? *(float*)(h + 0x19c) : 0; const int malus = e ? *(int*)(e + 0x14) : 0; DWORD q = (at[0] * 2654435761u) ^ (at[1] * 40503u) ^ name, k; memcpy(&k, &hurt, 4);
        q ^= q >> 15; sum += q * 0x2c1b3c6du; k = (k ^ name) * 2654435761u; harm += k ^ k >> 13; ++units; auto& w = was[i % 4096]; if (w.name != name) { put(0x4e524f42, name, kind ? *(DWORD*)(kind + 0xa8) : 0, at[0], at[1]); w = {name, id, 0, 0, now}; }
        if (hurt != w.hurt || malus != w.malus) { memcpy(&k, &hurt, 4); put(0x54525548, name, k, (DWORD)now, (DWORD)malus); w.hurt = hurt; w.malus = malus; } w.seen = now;
    }
    for (auto& w : was) if (w.name && w.seen != now) { put(0x454e4f47, w.name, (DWORD)now, 0, 0); w.name = 0; }
    out[0] = 0x50455453 + 1; out[1] = (DWORD)now; out[2] = units; out[3] = sum; out[4] = harm; WriteFile(f, out, o * 4, &done, nullptr); written += o * 4; if (!n) return;
    const DWORD h[4] = {0x50455453, n, (DWORD)now, 0}; WriteFile(f, h, sizeof h, &done, nullptr); WriteFile(f, v, n * 12, &done, nullptr); written += 16 + n * 12;
}
// A vehicle, helicopter or plane that is nearly destroyed gets the fire that the game shows on burning wrecks. The effect lasts two minutes, so it is lit again.
struct Drawn { DWORD label, at; }; static Drawn W[512]; // labels that were drawn lately: an enemy without one is not seen, and its fire must not give it away
static void Seen_(DWORD label) { Drawn& w = W[(label >> 4) % 512]; w.label = label; w.at = GetTickCount(); }
static bool Visible(const Arr& l, const Arr& c, DWORD id) {
    DWORD m = Of(l, id), v[3] = {}; if (!m) { DWORD k = Of(c, id); if (k) m = Of(l, *(DWORD*)(k + 0x10)); }
    if (!m || *(DWORD*)m != LABEL_MODULE_VT || !(m = *(DWORD*)(m + 0x10)) || !Rd(m, v, 4) || v[0] != LABEL_PICTURE_VT || !Rd(m + 0x1d8, v + 1, 4) || !v[1] || !Rd(v[1], v + 2, 4)) return false;
    const Drawn& w = W[(v[2] >> 4) % 512]; return w.label == v[2] && GetTickCount() - w.at < 1500;
}
// The small picture of the selected unit ("unit view") is a second model in a scene of its own. It copies the pose of the unit, but knows nothing of effects that were lit before the unit
// was selected. So it gets the same two words. There are two kinds: one model (viewer + 0xf4, its body at studio + 0xbc), or a list of parts {key, scene, body} at viewer + 0x104 with the
// number of the unit at viewer + 0x140. Interface thread; g_alight: the drawn units that burn now, only compared, never read.
static DWORD g_alight[32], g_alight_id[32]; static int g_alights; static const DWORD VIEWER_SLOT = 0x1a015d4u + 8, VIEWER_FN = 0x11f9de0u;
static void ViewFire(DWORD viewer) {
    struct Part { DWORD body, key; }; static Part had[12]; static int hads; static DWORD at, since; static bool on; static DWORD tag[5], smoke[5]; const DWORD now = GetTickCount();
    Part part[12] = {}; int n = 0; DWORD studio = 0, u = 0, b = 0, inner = 0, id = ~0u, list[2] = {}; Rd(viewer + 0xec, &studio, 4); Rd(viewer + 0xf4, &u, 4); Rd(viewer + 0x104, list, 8);
    if (studio && u && Rd(studio + 0xbc, &b, 4) && b) { part[n++] = {b, u}; Rd(u + 0x1c, &inner, 4); }
    else if (studio && list[1]) { Rd(viewer + 0x140, &id, 4); for (DWORD i = 0; i < (list[0] & 0x7ffffff) && n < 12; ++i) { DWORD e[3]; if (Rd(list[1] + 12 * i, e, 12) && e[0] && e[2]) part[n++] = {e[2], e[0]}; } }
    if (n != hads || memcmp(part, had, sizeof part) || now - at > 300) { memcpy(had, part, sizeof part); hads = n; on = false; } at = now; // another model, or the picture was away for a while
    bool burns = false; DWORD one = 0, one_id = ~0u; EnterCriticalSection(&g_cs);
    for (int i = 0; i < g_alights; ++i) { one = g_alight[i]; one_id = g_alight_id[i]; burns = burns || (u ? one == u || (inner && one == inner) : one_id == id); } LeaveCriticalSection(&g_cs);
    { static DWORD told[4]; static int times; DWORD t[4] = {u, id, one, (DWORD)n}; if (one && memcmp(t, told, sizeof t) && times < 30) { ++times; memcpy(told, t, sizeof t); Log("fire: unit view, model %08x %08x, unit %08x, %d part(s), studio %08x; one that burns: %08x, unit %08x%s\r\n", u, inner, id, n, studio, one, one_id, burns ? ", the same" : ""); } }
    if (!n) { on = false; return; }
    const bool again = burns && on && now - since > 115000; if (burns == on && !again) return;
    if (!tag[4]) { auto word = (void (__fastcall*)(DWORD*, void*, const char*))0x4e8800u; word(smoke, nullptr, "Stress_1"); word(smoke + 1, nullptr, "fumee_noire"); smoke[4] = 2; word(tag, nullptr, "Fx_Cadavre_Fire"); tag[4] = 1; }
    typedef void (__fastcall *Say)(DWORD*, void*, DWORD, DWORD*);
    for (int i = 0; i < n; ++i) { DWORD body = part[i].body; if (on) ((Say)0xf76020u)(&body, nullptr, part[i].key, tag), ((Say)0xf76020u)(&body, nullptr, part[i].key, smoke); if (burns) ((Say)0xf757e0u)(&body, nullptr, part[i].key, tag), ((Say)0xf757e0u)(&body, nullptr, part[i].key, smoke); }
    on = burns; since = now; static int said; if (++said <= 20) Log("fire: unit view %s\r\n", burns ? "burns" : "out");
}
static void __fastcall ViewerDraw(DWORD viewer, void* edx, DWORD context) { if (*(DWORD*)WORLD) ViewFire(viewer); ((void (__fastcall*)(DWORD, void*, DWORD))VIEWER_FN)(viewer, edx, context); }
static void Fires(int now, DWORD world) {
    static struct { DWORD id; int since; DWORD picture; } B[4096]; static DWORD lit_now[32], lit_id[32]; int lits = 0; static DWORD was; static int last; static bool any; const int points = FirePoints(); if (world != was || now < last) { memset(B, 0, sizeof B); any = false; } was = world; last = now; if (now % 5 || (!points && !any)) return; any = points != 0; // switched off: put the fires out once
    static DWORD tag[5], smoke[5]; if (!tag[4]) { auto word = (void (__fastcall*)(DWORD*, void*, const char*))0x4e8800u; word(smoke, nullptr, "Stress_1"); word(smoke + 1, nullptr, "fumee_noire"); smoke[4] = 2; word(tag, nullptr, "Fx_Cadavre_Fire"); tag[4] = 1; } // up to four words and their count
    const Arr d = Active(0x38), p = Active(PLACE), l = Active(LABEL, 0x40), c = Active(COMPANY); const int mine = Side(*(DWORD*)(world + 0x64));
    for (DWORD i = 0; i < d.count && i < 4096; ++i) {
        const DWORD m = d.at[i]; if (!m) { B[i].id = 0; continue; } const DWORD id = *(DWORD*)(m + 8), unit = Unit(id); if (!unit || !Of(p, id)) { B[i].id = 0; continue; }
        const float most = *(float*)(m + 0x194), left = most - *(float*)(m + 0x19c); bool burn = points && most > points && left > 0 && left < points + 0.5f, lit = B[i].id == id + 1; // + 1: unit 0 exists, 0 means empty
        if (burn) { const int type = ((int (__fastcall*)(DWORD, void*))0xa72d10u)(unit, nullptr); burn = type != 1 && (Side(Player(unit)) == mine || Visible(l, c, id)); } // 1: infantry
        const bool again = lit && burn && now - B[i].since > 575; if (burn && lit && lits < 32) lit_id[lits] = id, lit_now[lits++] = B[i].picture; if (burn == lit && !again) continue; DWORD key = id; const DWORD picture = ((DWORD (__cdecl*)(DWORD*))0xa72690u)(&key); if (!picture) { B[i].id = 0; continue; }
        Mark(6); if (lit) ((void (__fastcall*)(DWORD, void*, DWORD*))0xa78250u)(picture, nullptr, tag), ((void (__fastcall*)(DWORD, void*, DWORD*))0xa78250u)(picture, nullptr, smoke); if (burn) ((void (__fastcall*)(DWORD, void*, DWORD*))0xa73950u)(picture, nullptr, tag), ((void (__fastcall*)(DWORD, void*, DWORD*))0xa73950u)(picture, nullptr, smoke); B[i].id = burn ? id + 1 : 0; B[i].since = now; B[i].picture = *(DWORD*)(picture + 0x1c); if (burn && !lit && lits < 32) lit_id[lits] = id, lit_now[lits++] = B[i].picture;
        static int said; if (++said <= 200) Log("fire: unit %08x %s, strength %d of %d\r\n", id, !burn ? "out" : again ? "goes on" : "burns", (int)(left * 10), (int)(most * 10));
    }
    EnterCriticalSection(&g_cs); memcpy(g_alight, lit_now, 4 * lits); memcpy(g_alight_id, lit_id, 4 * lits); g_alights = lits; LeaveCriticalSection(&g_cs);
}

#include "view.h"
#include "fuel.h"
#include "group.h"
#include "fast.h"
#include "tips.h"
// --- zones
static OwnUnit g_own[1024]; static int g_owns; static CRITICAL_SECTION g_own_lock; static bool g_own_on;
static void Owns(DWORD w) { // in every step: where the player's units are, without wrecks and buildings. Interface only
    if (!g_own_on) return; const DWORD me = *(DWORD*)(w + 0x64); const Arr p = Active(PLACE); static OwnUnit o[1024]; int n = 0; for (DWORD i = 0; i < p.count && n < 1024; ++i) { const DWORD at = p.at[i], id = at ? *(DWORD*)(at + 8) : 0, u = at ? Unit(id) : 0; if (!u || Player(u) != me || Wreck(u, at) || !Mover(id)) continue; o[n].id = id + 1; const DWORD k = Both(COMPANY, id); o[n].name[0] = Named2(id); o[n].name[1] = k ? Named2(*(DWORD*)(k + 0x10)) : 0; RangesOf(id, o[n]); memcpy(o[n++].p, (const void*)(at + 0x30), 12); }
    EnterCriticalSection(&g_own_lock); memcpy(g_own, o, n * sizeof *o); g_owns = n; LeaveCriticalSection(&g_own_lock);
}
// What can stand before a light of a town (see Lamps in weather.cpp): units the player sees. Written down in every step while it is dark, drawn between the last two places.
static Solid g_solid[128]; static int g_solids; static DWORD g_solid_at, g_solid_step = 200;
static void Solids(DWORD world) {
    if (!LightsOn()) { g_solids = 0; return; } static Solid s[128]; int n = 0; const Arr p = Active(PLACE), l = Active(LABEL, 0x40), c = Active(COMPANY); const int mine = Side(*(DWORD*)(world + 0x64));
    for (DWORD i = 0; i < p.count && n < 128; ++i) { const DWORD at = p.at[i]; if (!at) continue; const DWORD id = *(DWORD*)(at + 8), u = Unit(id); if (!u || ((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1 || !(Side(Player(u)) == mine || Visible(l, c, id))) continue; // 1: infantry
        Solid& o = s[n]; o.id = id; memcpy(o.to, (const void*)(at + 0x30), 12); memcpy(o.nose, (const void*)(at + 0x70), 12); memcpy(o.from, o.to, 12); const Solid* was = nullptr; for (int k = 0; k < g_solids && !was; ++k) if (g_solid[k].id == id) was = &g_solid[k]; float way = 0; if (was) { const float dx = o.to[0] - was->to[0], dy = o.to[1] - was->to[1]; way = dx * dx + dy * dy; if (way < 4e9f) memcpy(o.from, was->to, 12); }
        o.kind = o.to[2] - Ground(o.to) < 1500 ? 0 : CargoFlies(id) ? 3 : way > 4000.0f * 4000.0f ? 2 : 1; ++n; }
    EnterCriticalSection(&g_own_lock); memcpy(g_solid, s, n * sizeof *s); g_solids = n; const DWORD now = GetTickCount(), past = now - g_solid_at; g_solid_at = now; if (past > 20 && past < 500) g_solid_step = past; LeaveCriticalSection(&g_own_lock);
}
static int SolidsNow(Solid* to, int most, float& part) { if (!g_own_on) return 0; EnterCriticalSection(&g_own_lock); const int n = g_solids < most ? g_solids : most; memcpy(to, g_solid, n * sizeof *to); part = (float)(GetTickCount() - g_solid_at) / g_solid_step; LeaveCriticalSection(&g_own_lock); if (part > 1) part = 1; return n; }
static int PickedUnits_(OwnUnit* to, int most) { // interface thread: the selected ones
    const Ids* l = g_view && g_view_world == *(DWORD*)WORLD ? Selected(g_view) : nullptr; if (!g_own_on || !l || !l->at || !l->count || l->count > 512) return 0; int n = 0; EnterCriticalSection(&g_own_lock);
    for (int i = 0; i < g_owns && n < most; ++i) for (DWORD k = 0; k < l->count; ++k) if (l->at[k] && (l->at[k] == g_own[i].name[0] || l->at[k] == g_own[i].name[1])) { to[n++] = g_own[i]; break; } LeaveCriticalSection(&g_own_lock); return n;
}
static int OwnUnits_(OwnUnit* to, int most) { if (!g_own_on) return 0; EnterCriticalSection(&g_own_lock); const int n = g_owns < most ? g_owns : most; memcpy(to, g_own, n * sizeof *to); LeaveCriticalSection(&g_own_lock); return n; }
static void __cdecl Zones() {
    Beat(0);
    if (const DWORD k = *(DWORD*)CLOCK, w = *(DWORD*)WORLD; k && w && *(DWORD*)KINDS) { const int now = *(int*)(k + 0xd0); WeatherStep(now, now % 900 ? 0 : Dice()); AfarStep(); if (g_own_on) Solids(w); Fires(now, w); CargoStep(now); Owns(w); Record(now); Tips(now); }
    if (!g_on) { ((void (__cdecl*)())ZONES_FN)(); return; }
    static int battle; const int b = Battle(), now = *(int*)(*(DWORD*)CLOCK + 0xd0); const DWORD w = *(DWORD*)WORLD; if (b != battle) memset(T, 0, sizeof T); battle = b; // a new battle
    TakeMove(); /* not only with the first missile: its first step would then differ from that of a computer that has seen one before */ Routes(); if (g_routes) { Paces(now); Traces(now); Fires_(now); } Bursts(now); Flight(); g_new = 0; Veterancy(g_ring && !InArmory() ? Side(*(DWORD*)(w + 0x64)) : -1); if (g_ring) Place(w); if (g_smile) Freights(w); // in every step
    struct { DWORD m, at, zone; } S[64]; int n = 0; DWORD manager = ((DWORD (__fastcall*)(DWORD, void*))0xab0120u)(*(DWORD*)CLOCK, nullptr); const Arr c = Active(COMMANDER), p = Active(PLACE);
    for (DWORD i = 0; i < c.count; ++i) {
        DWORD m = c.at[i], unit = m ? Unit(*(DWORD*)(m + 8)) : 0, at = m ? Of(p, *(DWORD*)(m + 8)) : 0; if (!unit || !at) continue;
        if (*(BYTE*)(m + 0x10) || n >= 64 || !manager || *(DWORD*)(manager + 4) != 2 || !Named(unit) || Ghost(*(DWORD*)(m + 8))) continue; // it stands: the game counts it anyway
        DWORD zone = ((DWORD (__fastcall*)(DWORD, void*, DWORD))0xc17390u)(manager, nullptr, at + 0x30); if (!zone) continue; // between the zones
        S[n].m = m; S[n].at = at; S[n].zone = *(DWORD*)(at + 0xdc); *(BYTE*)(m + 0x10) = 1; *(DWORD*)(at + 0xdc) = *(DWORD*)(zone + 4); ++n;
        static DWORD seen_m, seen_z = ~0u; if ((seen_m != m || seen_z != *(DWORD*)(zone + 4)) && ++g_said <= 300) Log("zone: moving command unit %08x counts in zone %d (game says %d)\r\n", *(DWORD*)(m + 8), *(DWORD*)(zone + 4), S[n - 1].zone); seen_m = m; seen_z = *(DWORD*)(zone + 4);
    }
    ((void (__cdecl*)())ZONES_FN)();
    for (int i = 0; i < n; ++i) { *(BYTE*)(S[i].m + 0x10) = 0; *(DWORD*)(S[i].at + 0xdc) = S[i].zone; }
}

// --- what the player's team sees: a turning circle around each command unit (raised units have the smiley, their two small arrows
// are gone: the setting Arrows is read but does nothing). Drawing only. The simulation step writes down places, the game's path drawer shows arrows; we move those arrows.
struct Item { DWORD id, part[16]; bool leader, used; float x, y; };
static Seen S[160]; static int g_count; static DWORD g_world, g_manager, g_next, g_last; static Item I[160]; static float g_turn;
static void Place(DWORD world) { EnterCriticalSection(&g_lock); memcpy(S, N, sizeof(Seen) * g_new); g_count = g_new; g_world = world; LeaveCriticalSection(&g_lock); }
static float Sin(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; float y = 1.27323954f * a - 0.405284735f * a * (a < 0 ? -a : a); return 0.225f * (y * (y < 0 ? -y : y) - y) + y; }
static void Clear(Item& t, DWORD manager) { for (auto& d : t.part) { if (d && g_manager == manager) EraseArrow(manager, d); d = 0; } t.used = false; }
static void Turn(Item& t, DWORD manager) { // puts the arrows of one unit where they belong now
    static const BYTE GOLD[4] = {70, 205, 255, 255}; /* blue, green, red, alpha */ const int parts = t.leader ? 16 : 2; const float r = t.leader ? g_radius : 2800.0f, step = 6.2831853f / parts, span = step * (t.leader ? 0.8f : 0.7f), start = t.leader ? g_turn * 0.2f : g_turn * 2;
    for (int k = 0; k < parts; ++k) {
        float a = start + k * step, b = a + span, p[3][3]; for (int j = 0; j < 3; ++j) { float w = j == 0 ? a : j == 1 ? b : (a + b) / 2; p[j][0] = t.x + r * Sin(w + 1.57079633f); p[j][1] = t.y + r * Sin(w); p[j][2] = 0; p[j][2] = Ground(p[j]); }
        float over = p[2][2] - (p[0][2] + p[1][2]) / 2; if (over < 0) over = 0; over += t.leader ? 350.0f : 900.0f; DWORD& d = t.part[k];
        if (!d) { d = DrawArrow(manager, p[0][0], p[0][1], p[1][0], p[1][1], GOLD, t.leader ? -1.0f : 0.5f); continue; }
        Path q; for (int j = 0; j < 3; ++j) { q.from[j] = p[0][j]; q.to[j] = p[1][j]; } q.from[2] += over; q.to[2] += over; memcpy(q.color, (const void*)(d + 0x24), 4); // color: keep
        ((void (__fastcall*)(DWORD, void*, const Path*))*(DWORD*)(*(DWORD*)d + 0xc))(d, nullptr, &q);
    }
}
static void __fastcall Draw(DWORD manager, void* edx, float time) {
    Beat(1);
    if (*(DWORD*)WORLD) { WeatherDraw(); Ruins(1); }
    DWORD now = GetTickCount(), past = now - g_last;
    if (g_on && *(DWORD*)CLOCK && *(DWORD*)WORLD && past >= 25) {
        EnterCriticalSection(&g_lock); g_last = now; if (past > 200) past = 200; const float s = past * 0.001f; g_turn += s; if (g_turn > 314.159265f) g_turn -= 314.159265f; // a whole number of turns for both speeds
        const int count = g_world == *(DWORD*)WORLD ? g_count : 0; if (g_manager != manager) { for (auto& t : I) Clear(t, manager); g_manager = manager; }
        for (auto& t : I) if (t.used) { // gone, or the drawer list was emptied
            const Seen* f = nullptr; for (int i = 0; i < count; ++i) if (S[i].id == t.id && S[i].leader == t.leader) f = &S[i]; if (!f) { Clear(t, manager); continue; }
            for (auto& d : t.part) if (d && !Alive(manager, d)) d = 0;
            float k = s * 6; if (k > 1) k = 1; float dx = f->x - t.x, dy = f->y - t.y; if (dx * dx + dy * dy > 1e9f) k = 1; t.x += dx * k; t.y += dy * k; // the simulation moves five times per second, the picture smoothly
        }
        for (int i = 0; i < count; ++i) {
            bool has = false; for (auto& t : I) if (t.used && t.id == S[i].id && t.leader == S[i].leader) has = true;
            if (!has && S[i].leader && g_circle) for (auto& t : I) if (!t.used) { t = {}; t.used = true; t.id = S[i].id; t.leader = S[i].leader; t.x = S[i].x; t.y = S[i].y; break; }
        }
        for (auto& t : I) if (t.used) Turn(t, manager);
        LeaveCriticalSection(&g_lock); if (g_routes) { Paint(manager); PaintReach(manager); }
    }
    ((void (__fastcall*)(DWORD, void*, float))g_next)(manager, edx, time);
}
// --- a small smiley next to the name label of each raised unit. Made of the game's own filled rectangles, which have soft
// edges: a round shape is a stack of rectangles with the same middle. No picture file is needed.
struct Pen { DWORD painter, to; float x, y, r; BYTE alpha; };
static void Box(const Pen& p, float x, float y, float w, float h, DWORD rgb) { // middle and half size, in parts of the radius
    const float at[4] = {p.x + (x - w) * p.r, p.y + (y - h) * p.r, p.x + (x + w) * p.r, p.y + (y + h) * p.r}; const BYTE color[4] = {(BYTE)rgb, (BYTE)(rgb >> 8), (BYTE)(rgb >> 16), p.alpha}; // blue first
    ((void (__fastcall*)(DWORD, void*, DWORD, const float*, float, const BYTE*, int))0x10df5b0u)(p.painter, nullptr, p.to, at, 1.0f, color, -1);
}
static void Round(const Pen& p, float x, float y, float w, float h, int n, DWORD rgb) { for (int i = 0; i < n; ++i) { float a = (i + 0.5f) / n * 1.57079633f; Box(p, x, y, w * Sin(a + 1.57079633f), h * Sin(a), rgb); } }
static void Smiley(const Pen& p) {
    const DWORD DARK = 0x2a1e06, YELLOW = 0xffd21f; Round(p, 0, 0, 1, 1, 7, DARK); Round(p, 0, 0, 0.86f, 0.86f, 7, YELLOW);
    Round(p, -0.31f, -0.26f, 0.12f, 0.2f, 2, DARK); Round(p, 0.31f, -0.26f, 0.12f, 0.2f, 2, DARK);
    for (int i = 0; i < 9; ++i) { float a = 0.42f + i * (3.14159265f - 0.84f) / 8; Box(p, 0.54f * Sin(a + 1.57079633f), 0.02f + 0.52f * Sin(a), 0.1f, 0.08f, DARK); }
}
// What a cargo plane carries: an inventory next to the name, one cell for each slot. A unit fills as many cells as it needs and has its sign in the middle of them.
static struct Freight { DWORD label, name[2]; int n, room; BYTE kind[13], size[13], full[13]; } F_[16]; static int g_freights;
static void Freights(DWORD world) { // in every step
    static Freight f[16]; int n = 0; const Arr p = Active(PLACE), l = Active(LABEL, 0x40), c = Active(COMPANY); const int mine = Side(*(DWORD*)(world + 0x64));
    for (DWORD i = 0; i < p.count && n < 16; ++i) if (p.at[i]) { const DWORD id = *(DWORD*)(p.at[i] + 8); f[n].n = CargoKinds(id, f[n].kind, f[n].size, f[n].full, 13); if (f[n].n < 0) continue; const DWORD u = Unit(id); if (!u || Side(Player(u)) != mine) continue; f[n].room = CargoSlots(id); const DWORD k = Of(c, id); f[n].name[0] = Named2(id); f[n].name[1] = k ? Named2(*(DWORD*)(k + 0x10)) : 0; if ((f[n].label = LabelOf(l, c, id))) ++n; }
    EnterCriticalSection(&g_lock); memcpy(F_, f, sizeof f); g_freights = n; LeaveCriticalSection(&g_lock);
}
static void Sign(const Pen& p, int kind) {
    static const float S[4][14][4] = {
        {{-0.02f, -0.66f, 0.17f, 0.17f}, {-0.02f, -0.8f, 0.12f, 0.06f}, {0, -0.2f, 0.24f, 0.3f}, {-0.42f, -0.36f, 0.62f, 0.055f}, {-0.72f, -0.42f, 0.12f, 0.03f}, {-0.28f, -0.2f, 0.2f, 0.09f}, {0.3f, -0.28f, 0.1f, 0.12f}, {0.02f, 0.22f, 0.24f, 0.16f}, {-0.28f, 0.24f, 0.22f, 0.11f}, {-0.42f, 0.52f, 0.11f, 0.3f}, {-0.5f, 0.8f, 0.18f, 0.07f}, {0.22f, 0.44f, 0.13f, 0.2f}, {0.32f, 0.68f, 0.24f, 0.1f}, {0.52f, 0.8f, 0.14f, 0.07f}},
        {{0, 0.12f, 0.92f, 0.22f}, {-0.05f, -0.14f, 0.7f, 0.1f}, {0.05f, -0.36f, 0.3f, 0.14f}, {-0.5f, -0.38f, 0.42f, 0.05f}, {-0.86f, 0.02f, 0.08f, 0.1f}, {0, 0.44f, 0.86f, 0.12f}, {-0.62f, 0.6f, 0.14f, 0.1f}, {-0.2f, 0.6f, 0.14f, 0.1f}, {0.22f, 0.6f, 0.14f, 0.1f}, {0.62f, 0.6f, 0.14f, 0.1f}},
        {{0, 0.2f, 0.96f, 0.16f}, {0.02f, -0.02f, 0.86f, 0.1f}, {0.16f, -0.3f, 0.46f, 0.2f}, {0.1f, -0.5f, 0.22f, 0.06f}, {-0.62f, -0.32f, 0.42f, 0.06f}, {-0.98f, -0.32f, 0.06f, 0.09f}, {0, 0.5f, 0.9f, 0.16f}, {0, 0.7f, 0.7f, 0.08f}},
        {{0, -0.62f, 0.72f, 0.07f}, {0, 0.62f, 0.72f, 0.07f}, {-0.65f, 0, 0.07f, 0.6f}, {0.65f, 0, 0.07f, 0.6f}, {0, 0, 0.42f, 0.09f}, {0, 0, 0.09f, 0.42f}}, // a crate with a cross
    }; for (int i = 0; i < 14; ++i) if (S[kind][i][2] > 0) Box(p, S[kind][i][0], S[kind][i][1], S[kind][i][2], S[kind][i][3], 0xffffff);
}
static bool Shown(DWORD part) { return part && (*(BYTE*)(part + 0x26) & 1); }
static float Inventory(Pen p, const Freight& f, float h) { // from the left edge p.x on; returns the right edge
    const int slots = f.room; const float cell = h * 0.31f, half = h * 0.33f, left = p.x, mid = p.y, gap = h * 0.022f; float x = left; static const DWORD BACK = 0x0c1410, NONE = 0x33423a, FULL[4] = {0x3f7d4a, 0x4a6f8a, 0x8a6a3a, 0x9a8a2e}; // infantry green, vehicles blue, tanks brown
    auto box = [&](float x0, float x1, float y, DWORD rgb) { p.r = 1; p.x = (x0 + x1) / 2; p.y = mid; Box(p, 0, 0, (x1 - x0) / 2, y, rgb); };
    box(left - gap * 1.5f, left + cell * slots + gap * 1.5f, half + gap * 1.5f, BACK); int used = 0;
    for (int i = 0; i < f.n && used < slots; ++i) { int s = f.size[i] < 1 ? 1 : f.size[i]; if (used + s > slots) s = slots - used; const float w = cell * s; const int k = f.kind[i] > 3 ? 1 : f.kind[i]; box(x + gap, x + w - gap, half - gap, FULL[k]); p.x = x + w / 2; p.y = mid; p.r = s == 1 ? cell * 0.52f : h * 0.27f; if (p.r > w * 0.48f && s > 1) p.r = w * 0.48f; Sign(p, k); if (f.full[i] <= 100) { const float a = x + gap * 2.5f, b = x + w - gap * 2.5f, q = f.full[i] / 100.0f, was = p.y; auto bar = [&](float x0, float x1, float thick, DWORD rgb) { if (x1 - x0 < 0.5f) return; p.r = 1; p.x = (x0 + x1) / 2; p.y = mid + half - gap * 3.2f; Box(p, 0, 0, (x1 - x0) / 2, thick, rgb); }; bar(a - gap * 0.8f, b + gap * 0.8f, gap * 2.4f, 0x0c1410); bar(a, a + (b - a) * q, gap * 1.5f, q > 0.5f ? 0x8fe08a : q > 0.2f ? 0xf0c040 : 0xe05040); p.y = was; } x += w; used += s; } // the bar: the supplies that are left
    for (; used < slots; ++used, x += cell) box(x + gap, x + cell - gap, half - gap, NONE); return left + cell * slots + gap * 1.5f;
}
static bool InUse(const Freight& f) { // interface thread: the inventory is only shown for a selected plane, and for five seconds after something went in or out
    static struct Last { DWORD name, sum, at; } l[16]; static int next; DWORD sum = f.n; for (int i = 0; i < f.n && i < 13; ++i) sum = sum * 31 + f.kind[i] * 16 + f.size[i];
    Last* m = nullptr; for (auto& x : l) if (x.name == f.name[0]) m = &x; const DWORD t = GetTickCount(); if (!m) { m = &l[next++ & 15]; *m = {f.name[0], sum, t - 60000}; } if (m->sum != sum) { m->sum = sum; m->at = t; } if (t - m->at < 5000) return true;
    if (!g_view || g_view_world != *(DWORD*)WORLD) return false; const Ids* s = Selected(g_view); if (!s || !s->at) return false; for (DWORD k = 0; k < s->count && k < 256; ++k) if (s->at[k] && (s->at[k] == f.name[0] || s->at[k] == f.name[1])) return true; return false;
}
static void __fastcall Label(DWORD label, void* edx, DWORD to) {
    RainDraw(to); BarrelHint(label, to);
    if (g_routes && Hidden(label)) return;
    Seen_(label);
    ((void (__fastcall*)(DWORD, void*, DWORD))LABEL_DRAW)(label, edx, to); if (*(BYTE*)(label + 0x148)) return; // hidden: part of a merged label
    bool mark = false; Freight load = {}; load.n = -1; EnterCriticalSection(&g_lock); if (g_on && g_icon && g_world && g_world == *(DWORD*)WORLD) for (int i = 0; i < g_count && !mark; ++i) mark = S[i].label == label;
    for (int i = 0; i < g_freights; ++i) if (F_[i].label == label) load = F_[i]; LeaveCriticalSection(&g_lock); if (load.n >= 0 && !InUse(load)) load.n = -1; if (!mark && load.n < 0) return;
    DWORD body = *(DWORD*)(label + 0xb8), other = *(DWORD*)(label + 0xe4); if (!Shown(body)) body = other; if (!Shown(body)) return;
    const float* b = (const float*)(body + 0x14); const float h = b[3] - b[1]; float x = b[2]; if (!(h > 2 && h < 400)) return;
    int guard = 0; for (DWORD end = body + 0x54, n = *(DWORD*)(body + 0x5c); n && n != end && guard < 32; n = *(DWORD*)(n + 8), ++guard) { // the game's own icons stand to the right of the name: go behind them
        DWORD part = n - 8; const float* q = (const float*)(part + 0x14); if (!Shown(part) || (*(DWORD*)part == ICONS_VT && !*(DWORD*)(part + 0x114))) continue;
        if (q[2] > x && q[2] < b[2] + 10 * h && q[3] - q[1] > 1 && q[1] < b[3] && q[3] > b[1]) x = q[2];
    }
    DWORD color = 0xffffffff; ((void (__fastcall*)(DWORD, void*, DWORD*))0x11b5940u)(label, nullptr, &color); if (!(color >> 24)) return; // fades with the label
    Pen p = {*(DWORD*)(*(DWORD*)(*(DWORD*)(*(DWORD*)(label + 0xb0) + 0x30) + 0x10) + 0x14), to, 0, 0, h * 0.36f, (BYTE)(color >> 24)}; p.y = (b[1] + b[3]) / 2; if (load.n >= 0) { p.x = x + h * 0.12f; x = Inventory(p, load, h); } if (!mark) return;
    p.r = h * g_icon * 0.005f; p.x = x + p.r + h * 0.08f; Smiley(p);
    static bool said; if (!said) { said = true; Log("smiley: first one, name box %d,%d to %d,%d, smiley at %d, radius %d\r\n", (int)b[0], (int)b[1], (int)b[2], (int)b[3], (int)p.x, (int)p.r); }
}
static bool Call(DWORD at, DWORD want, void* hook, DWORD* was) { // want 0: any target, remember it
    BYTE b[5]; DWORD old; if (!Rd(at, b, 5) || b[0] != 0xe8) return false; DWORD to = at + 5 + *(DWORD*)(b + 1); if (want && to != want) return false; if (was) *was = to;
    if (!hook) return true; if (!VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(DWORD*)(at + 1) = (DWORD)hook - (at + 5); VirtualProtect((void*)at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, 5); return true;
}
// The settings come from the mod's NDF data (schema.cpp). Without such data an optional text file is used.
// command.txt:  radius <metres, as the game shows them>
//               moving <name of a unit that holds zones while it drives, as in AliasName>   (any number of lines up to 8)
static bool On() {
    static char text[1024]; char *at = text, *w[2]; int v = 0, n; const bool file = ReadData(L"wgrd_data\\command.txt", text, sizeof text) != 0; if (!file && !CommandTypes()) return false;
    n = file ? NextLine(at, w, 2) : 0; bool ok = !file || (n == 2 && !strcmp(w[0], "radius") && Number(w[1], v) && v >= 50 && v <= 5000);
    while (file && ok && (n = NextLine(at, w, 2)) > 0) { ok = n == 2 && !strcmp(w[0], "moving") && g_names < 8 && strlen(w[1]) < 32; if (ok) { memcpy(g_name[g_names], w[1], strlen(w[1]) + 1); ++g_names; } }
    if (!ok) { Log("command: bad data file\r\n"); return false; } g_radius = v * METRE; g_on = file;
    if (!Call(ZONES_CALL, ZONES_FN, nullptr, nullptr)) { Log("command units off: unexpected game version\r\n"); return false; }
    InitializeCriticalSection(&g_lock); Watched(&g_lock, "command"); g_ring = Call(DRAW_CALL, 0, nullptr, &g_next) && Call(DRAW_CALL, 0, (void*)&Draw, nullptr);
    g_smile = g_ring && Swap(LABEL_SLOT, LABEL_DRAW, (void*)&Label, "smileys");
    // No rout: once a step the game looks at each company, whether all of its units have calmed down (0xbf6370, for each unit 0xbf5f30), and writes down whether it runs. Every unit is calm now. The look itself has to stay:
    // a plane that leaves gets the same mark (company + 0x71), only this look takes it away again, and only then the plane is back in the airport.
    { const bool calm = Call(0xbf65ecu, 0xbf5f30u, (void*)&Rallied, nullptr); Log("routs %s\r\n", calm ? "off" : "as in the game: unexpected game version"); }
    bool bang = Call(BANG_CALLS[0], BANG_FN, nullptr, nullptr) && Call(BANG_CALLS[1], BANG_FN, nullptr, nullptr); if (bang) for (DWORD c : BANG_CALLS) Call(c, BANG_FN, (void*)&Bang, nullptr); Log("cluster missiles %s\r\n", bang ? "on" : "off: unexpected game version");
    const bool booms = bang && Call(HIT_CALL, DO_HIT, nullptr, nullptr) && Call(WHERE_CALL, WHERE_FN, (void*)&Where, nullptr) && Call(POWER_CALL, POWER_FN, (void*)&Power, nullptr) && Call(LOOK_CALL, LOOK_FN, (void*)&Look, nullptr) && Call(HIT_CALL, DO_HIT, (void*)&DoHit, nullptr); Log("rocket artillery blasts %s\r\n", booms ? "on" : "off: unexpected game version");
    if (booms) DestructStart();
    Log("explosion of supply bases %s\r\n", booms && Call(KILLED_CALL, KILLED_FN, (void*)&Killed, nullptr) ? "on" : "off: unexpected game version");
    TipsStart();
    for (DWORD slot : COUNT_SLOTS) Swap(slot, COUNT_FN, (void*)&Counted, "missiles are no losses");
    Log("impact picture ahead of missiles %s\r\n", Call(SOON_CALL, SOON_FN, (void*)&Soon, nullptr) ? "off" : "on: unexpected game version");
    const bool orders = TakeOrders(); Log("waypoints with Shift %s\r\n", orders ? "on" : "off: unexpected game version");
    InitializeCriticalSection(&g_own_lock); Watched(&g_own_lock, "own units"); g_own_on = true; InitializeCriticalSection(&g_cs); Watched(&g_cs, "routes"); g_routes = orders && Call(PLACE_CALL, PLACE_FN, (void*)&TakePlace, nullptr); Viewing(); Swap(CHOICE_SLOT, CHOICE_FN, (void*)&ChoiceDraw, "unit panel with Tab"); Swap(VIEWER_SLOT, VIEWER_FN, (void*)&ViewerDraw, "fire in the unit view"); Log("planned missile routes %s\r\n", g_routes ? "on" : "off: unexpected game version");
    Log("missile launcher angle %s\r\n", Call(PITCH_CALL, PITCH_FN, (void*)&Pitch, nullptr) ? "on" : "off: unexpected game version");
    Log("spread of howitzers at the mouse %s\r\n", Call(SPREAD_CALL, SPREAD_FN, (void*)&Spread, nullptr) ? "on" : "off: unexpected game version");
    Log("missiles as targets %s\r\n", Kinds() ? "on" : "off: unexpected game version");
    Log("steerable missiles %s\r\n", Call(FLIGHT_CALL, FLIGHT_FN, (void*)&MissileStep, nullptr) ? "on" : "off: unexpected game version");
    bool r = Call(ZONES_CALL, ZONES_FN, (void*)&Zones, nullptr); Log("command units %s: radius %d m, %d units hold zones on the move, signs %s, smileys %s\r\n", r ? "on" : "off", v, g_names, g_ring ? "on" : "off", g_smile ? "on" : "off"); return r;
}
static void Settings(const AuraRow* r, const DWORD* unit, int units) { // while the game loads its NDF data, never during a battle
    if (!r) { if (!g_names) g_on = false; g_units = 0; return; } // the text file stays in use
    if (r->radius < 50 || r->radius > 5000 || r->circle > 1 || r->arrows > 1 || r->icon > 200) { Log("command: settings out of range (Radius 50 to 5000, Circle and Arrows 0 or 1, IconSize 0 to 200), off\r\n"); g_on = false; return; }
    g_units = 0; for (int i = 0; i < units && i < 256; ++i) { DWORD kind; if (unit[i] && Rd(unit[i], &kind, 4) && kind == UNIT_VT) g_unit[g_units++] = unit[i]; else Log("command: moving unit %d is not a unit\r\n", i); }
    g_names = 0; g_radius = r->radius * METRE; g_circle = r->circle; g_icon = r->icon; g_on = true;
    static DWORD before; if (!Falling(before, g_units)) Log("command: NDF settings: radius %d m, circle %d, arrows %d, icon %d%%, %d units hold zones on the move\r\n", r->radius, r->circle, r->arrows, r->icon, g_units);
}
}
int RouteKind(DWORD kind) { using namespace command; for (int i = 0; i < g_rack_kinds; ++i) if (g_rack_kind[i] == kind) return g_rack_live[i] ? 2 : g_rack_points[i] > 0 ? 1 : 0; return 0; } // 1: flies a planned route, 2: the player steers it in flight
void RouteSettings(const DWORD* unit, const DWORD* points, int n) { // while the game loads its NDF data
    using namespace command; g_rack_kinds = 0; for (int i = 0; i < n && i < 256; ++i) { DWORD kind; if (unit[i] && Rd(unit[i], &kind, 4) && kind == UNIT_VT) { int k = (int)points[i]; g_rack_live[g_rack_kinds] = k >= 100; if (k >= 100) k -= 100; g_rack_points[g_rack_kinds] = k < -2 || k > PLACES ? PLACES : k; g_rack_kind[g_rack_kinds++] = unit[i]; } }
    int far_ = 0; for (int i = 0; i < g_rack_kinds; ++i) far_ += !g_rack_points[i]; static DWORD before; if (!Falling(before, g_rack_kinds)) Log("route: %d kinds of launchers, %d of them ballistic\r\n", g_rack_kinds, far_);
}
int RouteClick(DWORD policy, const float* at, DWORD queue, float* to) { return command::Click(policy, at, queue, to); }
int RouteMouse(DWORD policy, DWORD ev, float* to) { return command::Mouse(policy, ev, to); }
void MissileFuel(int metres) { command::g_fuel = metres * command::METRE; }
void RouteDrop() { command::Drop(); }
void TowPace(DWORD id, float part) { command::TowPace_(id, part); }
void CommandSettings(const AuraRow* row, const DWORD* unit, int units) { command::Settings(row, unit, units); }
bool CommandStart() { return command::On(); }
int OwnUnits(OwnUnit* to, int most) { return command::OwnUnits_(to, most); }
int PickedUnits(OwnUnit* to, int most) { return command::PickedUnits_(to, most); }
bool GroupPanel(DWORD box, bool& draw) { return command::GroupPanel_(box, draw); }
void GroupClick(POINT p) { command::GroupClick_(p); }
void PaceKey() { command::PaceKey_(); }
bool TabKey(bool back) { return command::TabKey_(back); }
void DestructTruth(bool on) { command::Truth(on); }
void DestructAgain() { command::Again(); }
GoneMap WhatIsGone() { using namespace command; return {g_gone_, g_when, *(DWORD*)CLOCK ? Step() / 10 : 0, SIDE_, g_gone_n, g_cell0[0], g_cell0[1], g_cell_, {g_gone_box[0], g_gone_box[1], g_gone_box[2], g_gone_box[3]}, g_any_gone}; }
bool PathNamed(DWORD node, const char* what) { return command::PathHas(node, what, nullptr); }
bool Wooded(float x, float y) { using namespace command; return (GroundKey(x, y) & g_wood_keys) != 0 && !(GoneAt(x, y) & BALD); }
// For the far view: is anything gone at or next to this field, and what is to be painted at this place (paint.h).
static const BYTE FAR_ANY = 1 | 2 | 8 | 16;
bool FarGone(float x, float y) { using namespace command; const float c = g_cell_ * 0.9f; for (int j = -1; j < 2; ++j) for (int i = -1; i < 2; ++i) if (GoneAt(x + i * c, y + j * c) & FAR_ANY) return true; return false; }
int FarGround(float x, float y) {
    using namespace command; if (GoneAt(x, y) & (FALLEN | NEAR_FALLEN)) { const int town = TownState(x, y); const bool house = (GroundKey(x, y) & g_house_keys) != 0; if (town == 2) return house ? paint::HOUSE : paint::YARD; if (town == 1 && house) return paint::KEEP; }
    const float sway = g_cell_ * 1.5f, u = x + (paint::Wave((x + 3e6f) / 7000, (y + 3e6f) / 7000, 5) - 0.5f) * sway, v = y + (paint::Wave((x + 3e6f) / 7000, (y + 3e6f) / 7000, 55) - 0.5f) * sway; /* no edges like stairs */ const BYTE f = GoneAt(u, v);
    const bool wood = (GroundKey(x, y) & g_wood_keys) != 0; if (wood) return f & BALD ? paint::WOOD : paint::NOTHING;
    // beside it: crowns and shadows reach over the edge, and bushes that were hit are gone too. Only what is dark there is painted
    const float c = g_cell_ * 0.6f; BYTE near_ = f | GoneAt(x, y); for (int k = 0; k < 4; ++k) near_ |= GoneAt(x + (k == 0 ? c : k == 1 ? -c : 0), y + (k == 2 ? c : k == 3 ? -c : 0)); return near_ & (BALD | SCORCHED | FALLEN) && TownState(x, y) != 1 ? paint::LEFT : paint::NOTHING;
}
int TownState(float x, float y) { using namespace command; if (!*(DWORD*)DISTRICTS) return 0; const int id = District(x, y); if (id < 0) return 0; const Block* b = g_blocks_n ? BlockOf(id, false) : nullptr; return b && b->gone ? 2 : 1; } // 1 stands, 2 fallen
int SolidsAt(Solid* to, int most, float& part) { return command::SolidsNow(to, most, part); }
int TownId(float x, float y) { return *(DWORD*)command::DISTRICTS ? command::District(x, y) : -1; }
bool TownAt(const float* at) { return *(DWORD*)command::DISTRICTS && command::District(at[0], at[1]) >= 0; }
void DestructRuins(int from) { command::Ruins(from); }
bool PlaceUnit(DWORD id, float x, float y) { return command::PutUnit(id, x, y); }
