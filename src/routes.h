// Planned routes for ballistic missiles (part of command.cpp). The launcher is marked in the mod's NDF data with TRouteLauncherDescriptor ( Unit, Points ).
// Planning: button "fire position". One click = one missile. There are never more clicks than missiles left in the selected launchers (SHOTS at most); with the
// last one the launchers start, a right click starts earlier. Another click on a target sends one more missile there. Shift + click before a target: up to
// Points places on the way of that missile. A right click after such places takes the last one back. Several launchers take turns; one without a missile stays put.
// Points = 0: a ballistic missile, it flies no route. Points = -1: a cruise missile without a programmed route, it flies straight to its target. Points = -2: the same, but it cruises high.
// Such a missile needs no guidance and takes no orders. Steerable missiles of other launchers are not touched.
//
// On the way to the other computers: every order has a second point that only lines of units use. Each place of a route travels as a copy of the
// "fire position" order with the place packed into that second point. Every computer takes these copies out again (TakePlace) and keeps the places
// for the launcher. The last copy says "route complete" and is then carried out as a plain "fire position" order.
static const int PLACES = 5, SHOTS = 8; static const DWORD FIRE = 2;
struct Way { int n; float p[PLACES][2]; bool own; float goal[2]; }; // own: this missile has its own attack marker, sent apart from the order
struct Rack { DWORD id; Way next[SHOTS], way[SHOTS]; int count, taken, mine[SHOTS], quota; bool hold, seen; float aim[2]; int last; float close, real, held; }; static Rack R[64]; // one per launcher, by unit number
static DWORD g_rack_kind[256]; static int g_rack_points[256], g_rack_kinds; static bool g_rack_live[256]; // live: the player may take over the missile in flight
static bool RackUnit(DWORD unit) { DWORD d = unit ? *(DWORD*)(unit + 0xdc) : 0; if (!d) return false; for (int i = 0; i < g_rack_kinds; ++i) if (g_rack_kind[i] == d) return true; return false; }
static bool LiveOf(DWORD unit) { DWORD d = unit ? *(DWORD*)(unit + 0xdc) : 0; for (int i = 0; i < g_rack_kinds; ++i) if (g_rack_kind[i] == d) return g_rack_live[i]; return false; }
static int PointsOf(DWORD unit) { DWORD d = unit ? *(DWORD*)(unit + 0xdc) : 0; for (int i = 0; i < g_rack_kinds; ++i) if (g_rack_kind[i] == d) return g_rack_points[i]; return 0; }
static Rack* RackOf(DWORD id, bool make) { for (auto& r : R) if (r.id == id) return &r; if (make) for (auto& r : R) if (!r.id || !Unit(r.id)) { r = {}; r.id = id; return &r; } return nullptr; }
static DWORD Named2(DWORD id) { DWORD e = ((DWORD (__fastcall*)(DWORD*, void*))0xb006d0u)(&id, nullptr); return e ? *(DWORD*)(e + 0x1c) : 0; } // its number in the interface
// A place as two whole numbers (steps of 64 units, less than a metre), far away from every real place on a map.
static const float STEP64 = 64; static const int BIT = 1 << 23, SIGN = 0x2a, DONE = 62;
static void Pack(float* b, int slot, int x, int y) { b[0] = (float)(BIT | slot << 17 | (x + 65536)) * STEP64; b[1] = (float)(BIT | SIGN << 17 | (y + 65536)) * STEP64; }
static void PackPlace(float* b, int slot, const float* p) { Pack(b, slot, (int)(p[0] / STEP64), (int)(p[1] / STEP64)); }
static bool Unpack(const float* b, int& slot, int& x, int& y) {
    if (!(b[0] >= 5.3e8f && b[0] < 1.1e9f && b[1] >= 5.3e8f && b[1] < 1.1e9f)) return false; const int m = (int)(b[0] / STEP64), n = (int)(b[1] / STEP64); if ((n >> 17 & 63) != SIGN || !(m & BIT) || !(n & BIT)) return false;
    slot = m >> 17 & 63; x = (m & 0x1ffff) - 65536; y = (n & 0x1ffff) - 65536; return true;
}
// ---- ammunition ---- The weapon module has a list of stocks, one for each entry of Salves: shots in reserve, on their way into the magazine, in the magazine;
// parts per shot, shots of one salvo (the launcher stops after so many), total, parts per salvo; time until it is ready, state (1: reloading).
struct Stock { DWORD rest, going, magazine, shown, part, burst, total, salvo; float ready, ready2; DWORD state, used; }; struct Gun { Stock* stock; DWORD turret; };
static DWORD Both(DWORD kind, DWORD id) { const DWORD m = Of(Active(kind), id); return m ? m : Of(Idle(kind), id); } // also planes that are not on the map yet
// The launcher has fired what was asked for and waits for its next target. It is kept back with the clock of the reload, and the time at which the game itself would have it loaded is kept (real).
// State 4 is an empty launcher: nothing to hold. When a truck has brought a missile the game starts the clock (state 1), and only then it says something. Loaded otherwise: ready now.
static void Wait(Stock* s, float& real, float& held, float now) {
    if (s->state == 4) { real = held = 0; return; } if (s->state != 1) real = now; else if (s->ready2 != held) real = s->ready2;
    s->state = 1; held = real > now + 2 ? real : now + 2; s->ready = s->ready2 = held;
}
static void Free(Stock* s, float real, float held, float now) { if (s->state == 1 && s->ready2 == held) s->ready = s->ready2 = real > now ? real : now; } // the next order: the rest of the reload still has to pass
static Gun GunOf(DWORD id) { // the weapon with the planned missiles: indirect missile ammunition
    Gun g = {}; const DWORD m = Both(0x208, id); if (!m || *(DWORD*)m != 0x19bf3a8u) return g; const DWORD* t = *(const DWORD**)(m + 0x20);
    for (DWORD i = 0, n = *(DWORD*)(m + 0x24); t && i < n && i < 16; ++i) for (DWORD k = 0, at = *(DWORD*)(t[i] + 0x20), c = *(DWORD*)(t[i] + 0x24); at && k < c && k < 16; ++k, at += 0x70) {
        const DWORD d = *(DWORD*)(at + 0x14), ammo = d ? *(DWORD*)(d + 0xc) : 0, s = *(DWORD*)(at + 0x6c); if (ammo && s && *(DWORD*)(ammo + 0xec) == 5 && *(BYTE*)(ammo + 0xf1)) { g.stock = (Stock*)s; g.turret = t[i]; return g; }
    }
    return g;
}
static int Left(DWORD id) { const Gun g = GunOf(id); return g.stock && g.stock->part ? (int)((g.stock->rest + g.stock->going + g.stock->magazine) / g.stock->part) : 0; }
static void Burst(const Gun& g, int shots) { if (g.stock && g.stock->part) { const int most = (int)(g.stock->salvo / g.stock->part); g.stock->burst = shots > 0 && shots < most ? shots : most; } }
// ---- every computer: an order for a place is carried out ----
static const DWORD PLACE_CALL = 0xb3157eu, PLACE_FN = 0xb31620u; struct List { DWORD* at; DWORD count; };
typedef DWORD (__cdecl *PlaceFn)(const List*, const List*, const float*, const float*, DWORD, DWORD, DWORD, DWORD, DWORD);
static void Paced(const List* units, bool on); static void Hastes(const List* units, bool on); static void See(DWORD policy); static void Queued(const List* units, const List* targets, const float* a, DWORD how);
static void RoutesNew(); static DWORD __cdecl TakePlace(const List* units, const List* targets, const float* a, const float* b, DWORD c, DWORD d, DWORD e, DWORD f, DWORD g) {
    RoutesNew();
    int slot, x, y; bool ours = Unpack(b, slot, x, y); float plain[2] = {a[0], a[1]}; const bool marked = ours && slot == 61, pace = marked && !(x & 2), hasty = marked && (x & 1); /* bits: 1 fast howitzers, 2 no group speed */ if (marked) { ours = false; b = plain; }
    if (!ours) { Queued(units, targets, a, c); Paced(units, pace); Hastes(units, hasty); CargoOrder(units ? units->at : nullptr, units && !(targets && targets->count) ? units->count : 0, a); }
    if (g_rack_kinds) {
        int hit = 0; Rack* given[64]; static DWORD keep[64]; static List some; bool none[64] = {}, any[64] = {}; int from[64];
        for (int pass = 0; pass < 2; ++pass) { const Arr p = pass ? Idle(PLACE) : Active(PLACE); for (DWORD i = 0; i < p.count; ++i) { // on the map, then those that still wait for their first flight
            const DWORD at = p.at[i], id = at ? *(DWORD*)(at + 8) : 0, unit = at ? Unit(id) : 0; if (!RackUnit(unit)) continue; const DWORD m = Both(COMPANY, id), group = m ? *(DWORD*)(m + 0x10) : 0; int in = -1;
            for (DWORD j = 0; units && j < units->count; ++j) if (units->at[j] == id || (group && units->at[j] == group)) in = (int)j; if (in < 0) continue;
            Rack* r = RackOf(id, ours); if (!r || hit >= 64) continue; bool twice = false; for (int j = 0; j < hit; ++j) if (given[j] == r) twice = true; if (twice) continue; from[hit] = in; given[hit++] = r;
            if (!ours) { r->count = r->taken = r->quota = 0; r->hold = false; Burst(GunOf(id), 0); } // any other order: the route is dropped
            else if (slot == DONE) { if (r->hold && r->taken >= r->quota) { const Gun g = GunOf(id); if (g.stock) Free(g.stock, r->real, r->held, Now()); } r->count = (y >> 9 & 7) + 1; for (int j = 0; j < SHOTS; ++j) { r->next[j].n = (j < 5 ? x >> 3 * j : y >> 3 * (j - 5)) & 7; if (r->next[j].n > PLACES) r->next[j].n = 0; r->next[j].own = j > 0; } memcpy(r->way, r->next, sizeof r->way); r->taken = r->quota = 0; r->hold = true; r->seen = false; r->close = 0; r->aim[0] = a[0]; r->aim[1] = a[1]; }
            else if (slot < 6 * SHOTS) { Way& w = r->next[slot / 6]; float* q = slot % 6 < PLACES ? w.p[slot % 6] : w.goal; q[0] = x * STEP64; q[1] = y * STEP64; }
        } }
        for (int i = 1; i < hit; ++i) for (int k = i; k && (from[k] < from[k - 1] || (from[k] == from[k - 1] && Named2(given[k]->id) < Named2(given[k - 1]->id))); --k) { Rack* const r = given[k]; given[k] = given[k - 1]; given[k - 1] = r; const int f = from[k]; from[k] = from[k - 1]; from[k - 1] = f; } // as in the order, not as in the game's list: that one differs from computer to computer, and so would the targets
        if (ours && slot == DONE && hit) { // the launchers take turns; nobody gets more targets than missiles
            int left[64], next = 0; for (int i = 0; i < hit; ++i) left[i] = Left(given[i]->id);
            for (int j = 0; j < given[0]->count; ++j) for (int t = 0; t < hit; ++t) { const int i = (next + t) % hit; if (given[i]->quota < left[i] && given[i]->quota < SHOTS) { given[i]->mine[given[i]->quota++] = j; next = i + 1; break; } }
            for (int i = 0; i < hit; ++i) { Burst(GunOf(given[i]->id), given[i]->quota); if (from[i] < 64) { none[from[i]] = true; if (given[i]->quota) any[from[i]] = true; } }
            some.at = keep; some.count = 0; for (DWORD j = 0; j < units->count && j < 64; ++j) if (!none[j] || any[j]) keep[some.count++] = units->at[j];
            static int said; if (++said <= 60) Log("route: %d targets for %d launchers, the first one has %d missiles and fires %d, places on the way %d %d %d %d\r\n", given[0]->count, hit, left[0], given[0]->quota, x & 7, x >> 3 & 7, x >> 6 & 7, x >> 9 & 7);
            if (!some.count) return 0; if (units->count <= 64) units = &some;
        }
    }
    if (ours && slot != DONE) return 0; if (ours) b = plain;
    return ((PlaceFn)PLACE_FN)(units, targets, a, b, c, d, e, f, g);
}
// ---- the player's own computer: clicks ----
struct Plan { float p[SHOTS][PLACES][2], goal[SHOTS][3]; int n[SHOTS], stage; bool on; int most, shots; DWORD manager; }; static Plan g_plan; static Plan g_sent[8]; static int g_sent_at; // stage: which missile
static float g_mouse[2]; static bool g_mouse_ok; static CRITICAL_SECTION g_cs; static bool g_routes;
static struct Mine { DWORD id[2]; float x, y; int points, left; bool out; } g_mine[64]; static int g_mines; // the player's launchers, written in every step
struct Ids { DWORD a, b; const DWORD* at; DWORD count; };
static const Ids* Selected(DWORD view) { DWORD s = ((DWORD (__fastcall*)(DWORD, void*))0x59d510u)(view, nullptr); return s ? ((const Ids* (__fastcall*)(DWORD, void*))0x1318dc0u)(s, nullptr) : nullptr; }
static bool AnyRack(const Ids* l, int& shots) { // is one of the planned launchers selected, and how many missiles do they have together?
    shots = 0; bool any = false; if (!l || !l->at || !l->count || l->count > 256) return false;
    for (int k = 0; k < g_mines; ++k) for (DWORD i = 0; i < l->count; ++i) if (l->at[i] && (g_mine[k].id[0] == l->at[i] || g_mine[k].id[1] == l->at[i])) { any = true; shots += g_mine[k].left; break; }
    if (shots > SHOTS) shots = SHOTS; return any;
}
static int Most(const Ids* l) { int most = PLACES; for (DWORD i = 0; i < l->count; ++i) for (int k = 0; k < g_mines; ++k) if ((g_mine[k].id[0] == l->at[i] || g_mine[k].id[1] == l->at[i]) && g_mine[k].points < most) most = g_mine[k].points; return most; }
static float g_from[2]; static DWORD g_from_id; static bool g_from_out; // where the lines start; out: the plane is not on the map yet
static void From(const Ids* l) { g_from_id = 0; for (DWORD i = 0; i < l->count && !g_from_id; ++i) for (int k = 0; k < g_mines && !g_from_id; ++k) if (l->at[i] && (g_mine[k].id[0] == l->at[i] || g_mine[k].id[1] == l->at[i])) { g_from_id = l->at[i]; g_from[0] = g_mine[k].x; g_from[1] = g_mine[k].y; g_from_out = g_mine[k].out; } }
static void Send(float* to) { // the order itself goes to the first attack marker; ShiftOrder adds the rest
    memcpy(to, g_plan.goal[0], 12); g_sent[g_sent_at++ & 7] = g_plan; Log("route: planned, %d of %d missiles\r\n", g_plan.stage, g_plan.shots); g_plan.on = false;
}
static int Click(DWORD policy, const float* at, DWORD queue, float* to) { // 0: a normal click, 1: taken, 2: carry on with the place "to" and without Shift
    if (!g_routes || !g_rack_kinds) return 0; const DWORD view = *(DWORD*)(policy + 0x10), manager = ((DWORD (__fastcall*)(DWORD, void*))0x51a500u)(view, nullptr); int r = 0; const Ids* l = Selected(view); int shots = 0; EnterCriticalSection(&g_cs); // no game function is called while the lock is held
    if (!manager || *(DWORD*)(manager + 0xc) != FIRE || !AnyRack(l, shots) || !(at[0] > -4e6f && at[0] < 4e6f && at[1] > -4e6f && at[1] < 4e6f)) g_plan.on = false;
    else {
        if (!g_plan.on) { g_plan = {}; g_plan.on = true; g_plan.manager = manager; g_plan.most = Most(l); From(l); } g_plan.shots = shots;
        const int k = g_plan.stage; r = 1;
        if (!shots) { static int said; if (++said <= 10) Log("route: no missiles left\r\n"); if (!k) g_plan.on = false; } else
        if (((queue & 0xff) || GetAsyncKeyState(VK_SHIFT) < 0) && g_plan.most > 0) { static int told; if (++told <= 20) Log("route: place for missile %d (Shift %d)\r\n", k + 1, (int)(queue & 0xff)); int& n = g_plan.n[k]; if (n < g_plan.most) { g_plan.p[k][n][0] = at[0]; g_plan.p[k][n][1] = at[1]; ++n; } }
        else {
            if (k < SHOTS) {
                memcpy(g_plan.goal[k], at, 12);
                for (int j = 0; j < k; ++j) { const float x = at[0] - g_plan.goal[j][0], y = at[1] - g_plan.goal[j][1]; if (x * x + y * y < 6e7f) { memcpy(g_plan.goal[k], g_plan.goal[j], 12); if (!g_plan.n[k]) { g_plan.n[k] = g_plan.n[j]; memcpy(g_plan.p[k], g_plan.p[j], sizeof g_plan.p[k]); } break; } } // the same target again: one more missile, the same way
                ++g_plan.stage;
            }
            if (g_plan.stage >= shots) { Send(to); r = 2; }
        }
    }
    LeaveCriticalSection(&g_cs); return r;
}
static int Mouse(DWORD policy, DWORD ev, float* to) { // 0: normal, 1: a right click was used here, 2: used, and the order goes out with the place "to"
    See(policy);
    if (!g_routes || !g_plan.on || *(BYTE*)(ev + 0x33) || *(DWORD*)(ev + 0x34)) return 0; int r = 0;
    struct alignas(16) { BYTE ok, a[15]; float at[4]; BYTE b[64]; } hit = {}; ((void (__fastcall*)(DWORD, void*, void*, DWORD))0x998300u)(*(DWORD*)(policy + 0x14), nullptr, &hit, ev); EnterCriticalSection(&g_cs);
    g_mouse_ok = hit.ok && hit.at[0] > -4e6f && hit.at[0] < 4e6f && hit.at[1] > -4e6f && hit.at[1] < 4e6f; if (g_mouse_ok) { g_mouse[0] = hit.at[0]; g_mouse[1] = hit.at[1]; }
    if (g_plan.on && *(DWORD*)(ev + 0x3c) == 2) { int& n = g_plan.n[g_plan.stage]; r = 1; if (n) { --n; if (!n && !g_plan.stage) g_plan.on = false; } else if (g_plan.stage) { Send(to); r = 2; } else { g_plan.on = false; r = 0; } }
    LeaveCriticalSection(&g_cs); return r;
}
struct Show { int n, kind, more; bool open; float p[PLACES + 2][2]; }; static Show g_show[40]; static int g_shows; static DWORD g_show_world; // open: no attack marker at the end yet
// Planned missiles have no name label: the player cannot do anything with them.
static DWORD g_hide[40]; static int g_hides;
static bool Hidden(DWORD label) { if (!g_hides) return false; bool r = false; EnterCriticalSection(&g_cs); if (g_show_world == *(DWORD*)WORLD) for (int i = 0; i < g_hides && !r; ++i) r = g_hide[i] == label; LeaveCriticalSection(&g_cs); return r; }
static DWORD LabelOf(const Arr& l, const Arr& c, DWORD id) { // see Labels
    DWORD m = Of(l, id), v[3] = {}; if (!m) { DWORD k = Of(c, id); if (k) m = Of(l, *(DWORD*)(k + 0x10)); }
    return m && *(DWORD*)m == LABEL_MODULE_VT && (m = *(DWORD*)(m + 0x10)) && Rd(m, v, 4) && v[0] == LABEL_PICTURE_VT && Rd(m + 0x1d8, v + 1, 4) && v[1] && Rd(v[1], v + 2, 4) ? v[2] : 0;
}
static void Drop() { if (g_routes) { EnterCriticalSection(&g_cs); g_plan.on = false; LeaveCriticalSection(&g_cs); } }
// The order leaves the interface (called from ShiftOrder): at[1..7] are the values of the game's own function, at[4] is the second point.
static bool g_busy; // the copies are on their way
static void Attach(DWORD* at) {
    static float b[2]; bool& busy = g_busy; if (!g_routes || busy || at[0] != 0xbd7945u) return; const float* a = (const float*)at[3]; Plan s; bool have = false; EnterCriticalSection(&g_cs);
    for (auto& q : g_sent) if (q.stage && q.goal[0][0] == a[0] && q.goal[0][1] == a[1]) { s = q; q.stage = 0; have = true; } LeaveCriticalSection(&g_cs); if (!have) return;
    auto copy = [&](int slot, const float* p) { PackPlace(b, slot, p); ((DWORD (__cdecl*)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD))0xb361b0u)(at[1], at[2], at[3], (DWORD)b, at[5], at[6], at[7]); };
    busy = true; int x = 0, y = (s.stage - 1) << 9; for (int j = 0; j < s.stage; ++j) { for (int i = 0; i < s.n[j]; ++i) copy(6 * j + i, s.p[j][i]); if (j) copy(6 * j + 5, s.goal[j]); (j < 5 ? x : y) |= s.n[j] << 3 * (j < 5 ? j : j - 5); } busy = false;
    Pack(b, DONE, x, y); at[4] = (DWORD)b;
}
// ---- drawing: planned and flown routes of the player ----
struct Leg { float a[2], b[2]; int kind; }; struct Piece { DWORD d; Leg at; }; static const int PIECES = 1600; static Piece Q[PIECES]; static DWORD g_piece_manager;
static float Length(float v) { __asm__("sqrtss %1, %0" : "=x"(v) : "x"(v)); return v; }
// The first way starts at the missile or the plane, which moves all the time. Its pieces are cut from the far end on, along the line on which it was first seen, so that they stay
// where they are and only the nearest one gets shorter. Cut from the moving end, every piece would be new in every picture, and that flickers.
static struct Began { float end[2], start[2]; int kind; DWORD at; } g_seen[64];
static const float* StartOf(const float* from, const float* to, int kind) {
    const DWORD now = GetTickCount(); Began* free = g_seen; for (auto& q : g_seen) {
        if (q.at && q.kind == kind && q.end[0] == to[0] && q.end[1] == to[1] && now - q.at < 3000) { // still near the old line, and on the way to its end?
            const float x = to[0] - q.start[0], y = to[1] - q.start[1], u = from[0] - q.start[0], v = from[1] - q.start[1], len = x * x + y * y, along = u * x + v * y, off = u * y - v * x;
            if (len > 0 && along > -0.0001f * len && along <= len && off * off < len * 1.6e7f) { q.at = now; return q.start; } free = &q; break;
        }
        if (now - q.at > now - free->at) free = &q;
    }
    *free = {{to[0], to[1]}, {from[0], from[1]}, kind, now ? now : 1}; return free->start;
}
static void Legs(const Show& s, Leg* l, int& n) {
    for (int i = 0; i + 1 < s.n; ++i) {
        const float *from = s.p[i], *b = s.p[i + 1]; const int kind = !s.open && i + 2 == s.n ? 4 : s.kind; const float* a = i ? from : StartOf(from, b, kind * 8 + s.kind); // the last way, onto the target, is red
        const float dx = a[0] - b[0], dy = a[1] - b[1], len = Length(dx * dx + dy * dy), x = from[0] - b[0], y = from[1] - b[1], left = Length(x * x + y * y), CUT = left > 1.2e6f ? 150000.0f : 75000.0f; if (left < 1 || len < 1) continue;
        for (int j = 0; CUT * j < left && n < PIECES; ++j) { const float f = CUT * j / len, g = CUT * (j + 1) / len; const bool last = CUT * (j + 1) >= left; l[n++] = {{last ? from[0] : b[0] + dx * g, last ? from[1] : b[1] + dy * g}, {b[0] + dx * f, b[1] + dy * f}, kind}; }
    }
    // the attack marker: a small ring and four arrows that point at it
    static const float C[9][2] = {{1, 0}, {0.707f, 0.707f}, {0, 1}, {-0.707f, 0.707f}, {-1, 0}, {-0.707f, -0.707f}, {0, -1}, {0.707f, -0.707f}, {1, 0}}; if (s.open || s.n < 1) return; const float *m = s.p[s.n - 1], r = 4500 + 2600.0f * s.more, in = 5500, out = 13500; // another ring for every further missile onto the same target
    for (int k = 0; k < 8 && n < PIECES; ++k) l[n++] = {{m[0] + r * C[k][0], m[1] + r * C[k][1]}, {m[0] + r * C[k + 1][0], m[1] + r * C[k + 1][1]}, 5};
    if (!s.more) for (int k = 1; k < 8 && n < PIECES; k += 2) l[n++] = {{m[0] + out * C[k][0], m[1] + out * C[k][1]}, {m[0] + in * C[k][0], m[1] + in * C[k][1]}, 5};
}
static void PaintWays(Leg* l, int& n); static void PaintFires(Leg* l, int& n); static void Picked_();
static void Paint(DWORD manager) { // interface thread
    static const BYTE COLOR[10][4] = {{60, 170, 255, 255}, {255, 190, 70, 255}, {90, 230, 120, 255}, {240, 110, 220, 255}, {0, 0, 255, 255}, {0, 0, 255, 255}, {150, 255, 170, 255}, {60, 220, 255, 255}, {70, 80, 255, 255}, {255, 180, 90, 255}}; // the last four: move green, fast move yellow, attack red, reverse blue; the others: blue, green, red, alpha: one colour for each missile, red for the attack and its marker
    static const float WIDTH[10] = {0.24f, 0.24f, 0.24f, 0.24f, 0.24f, 0.2f, 0.16f, 0.16f, 0.16f, 0.16f};
    static Leg l[PIECES]; int n = 0; Picked_(); EnterCriticalSection(&g_cs); if (g_piece_manager != manager) { for (auto& q : Q) q.d = 0; g_piece_manager = manager; }
    DWORD type; if (g_plan.on && (!Rd(g_plan.manager + 0xc, &type, 4) || type != FIRE)) g_plan.on = false; // the game left "choose a place"
    if (g_show_world == *(DWORD*)WORLD) for (int i = 0; i < g_shows; ++i) Legs(g_show[i], l, n);
    if (g_plan.on) for (int j = 0; j <= g_plan.stage && j < SHOTS && j < g_plan.shots; ++j) {
        Show s = {}; s.kind = j % 4; if (!g_from_out) { s.n = 1; memcpy(s.p[0], g_from, 8); } if (j < g_plan.stage) for (int i = 0; i < j; ++i) if (g_plan.goal[i][0] == g_plan.goal[j][0] && g_plan.goal[i][1] == g_plan.goal[j][1]) ++s.more; for (int i = 0; i < g_plan.n[j]; ++i) memcpy(s.p[s.n++], g_plan.p[j][i], 8);
        if (j < g_plan.stage) memcpy(s.p[s.n++], g_plan.goal[j], 8); else { s.open = true; if (g_mouse_ok) memcpy(s.p[s.n++], g_mouse, 8); } Legs(s, l, n);
    }
    PaintWays(l, n); PaintFires(l, n);
    LeaveCriticalSection(&g_cs); // the lines themselves belong to this thread
    // Each piece of a line stays the same object as long as it lies where it is; otherwise the whole net would be laid anew whenever one unit passes a bend, and that flickers.
    static short first[2048], next[PIECES], piece[PIECES]; static bool taken[PIECES]; auto mix = [](const float* p, int kind) { const DWORD *w = (const DWORD*)p; DWORD h = (w[0] * 31 + w[1]) * 2654435761u + kind * 97; return (h ^ h >> 15) & 2047; };
    memset(first, -1, sizeof first); memset(taken, 0, sizeof taken); for (int k = 0; k < n; ++k) piece[k] = -1;
    for (int i = 0; i < PIECES; ++i) { Piece& q = Q[i]; if (q.d && !Alive(manager, q.d)) q.d = 0; if (!q.d) continue; const DWORD h = mix(q.at.b, q.at.kind); next[i] = first[h]; first[h] = (short)i; } // by their far end: the near end moves with the unit
    for (int pass = 0; pass < 2; ++pass) for (int k = 0; k < n; ++k) if (piece[k] < 0) for (int i = first[mix(l[k].b, l[k].kind)]; i >= 0; i = next[i]) if (!taken[i] && Q[i].at.kind == l[k].kind && !memcmp(Q[i].at.b, l[k].b, 8) && (pass || !memcmp(Q[i].at.a, l[k].a, 8))) { taken[i] = true; piece[k] = (short)i; break; }
    for (int k = 0, i = 0; k < n; ++k) if (piece[k] < 0) { // a line that follows the mouse or a turning missile: move an old piece of the same colour instead of making a new one
        for (int c = 0; c < PIECES; ++c, i = (i + 1) % PIECES) if (Q[i].d && !taken[i] && Q[i].at.kind == l[k].kind) { taken[i] = true; piece[k] = (short)i; break; }
    }
    for (int i = 0; i < PIECES; ++i) if (Q[i].d && !taken[i]) { EraseArrow(manager, Q[i].d); Q[i].d = 0; }
    for (int k = 0, open = 0; k < n; ++k) {
        const Leg& w = l[k]; bool fresh = piece[k] < 0; if (fresh) { while (open < PIECES && taken[open]) ++open; if (open >= PIECES) break; taken[open] = true; piece[k] = (short)open; } Piece& q = Q[piece[k]];
        if (!fresh) { float moved = 0; for (int e = 0; e < 2; ++e) { const float u = w.a[e] - q.at.a[e], v = w.b[e] - q.at.b[e]; moved += u * u + v * v; } if (moved < 90000) continue; }
        else q.d = DrawArrow(manager, w.a[0], w.a[1], w.b[0], w.b[1], COLOR[w.kind], WIDTH[w.kind]); if (!q.d) continue; q.at = w;
        Path t; float z[2], up = 0; for (int e = 0; e < 2; ++e) { const float g[3] = {e ? w.b[0] : w.a[0], e ? w.b[1] : w.a[1], 0}; z[e] = Ground(g); }
        for (int e = 1; e < 8; ++e) { const float f = e / 8.0f, g[3] = {w.a[0] + (w.b[0] - w.a[0]) * f, w.a[1] + (w.b[1] - w.a[1]) * f, 0}, over = Ground(g) - (z[0] + (z[1] - z[0]) * f); if (over > up) up = over; } // over the hills
        t.from[0] = w.a[0]; t.from[1] = w.a[1]; t.from[2] = z[0] + up + 900; t.to[0] = w.b[0]; t.to[1] = w.b[1]; t.to[2] = z[1] + up + 900; memcpy(t.color, (const void*)(q.d + 0x24), 4);
        ((void (__fastcall*)(DWORD, void*, const Path*))*(DWORD*)(*(DWORD*)q.d + 0xc))(q.d, nullptr, &t);
    }
}
