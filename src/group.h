// Part of command.cpp: "group speed" and the lines that show where units are going.
// Group speed: while the button is on, a move order for several ground units says so, and all of them keep to the speed of the slowest one until they are there or get another order.
// The order carries it to the other computers in its second point, like the places of a route (slot PACE), so every computer slows down the same units in the same step.
static const int PACE = 61; static volatile LONG g_group_on; static const DWORD LAND_VT = 0x199f658u, HELI_VT = 0x19ba3fcu, SPEED_FN = 0xb1b2a0u;
static DWORD Mover(DWORD id) { return ((DWORD (__cdecl*)(DWORD*))0xb9cb90u)(&id); } // the module that moves this unit
struct Pace { DWORD id; float base, road, bonus, x, y, wish, own; int since; }; static Pace G[512];
static void SetSpeed(DWORD h, float v) { ((void (__fastcall*)(DWORD, void*, float))SPEED_FN)(h, nullptr, v); }
static void Free(Pace& p) { const DWORD h = Unit(p.id) ? Mover(p.id) : 0; if (h && *(DWORD*)h == LAND_VT && p.own > 0 && *(float*)(h + 0x160) == p.own) SetSpeed(h, p.wish); p.id = 0; }
static bool In(const List* l, DWORD id) { const DWORD m = Both(COMPANY, id), group = m ? *(DWORD*)(m + 0x10) : 0; for (DWORD j = 0; j < l->count; ++j) if (l->at[j] == id || (group && l->at[j] == group)) return true; return false; }
static void PacesNew() { static int seen; const int b = Battle(); if (b != seen) memset(G, 0, sizeof G); seen = b; }
static void Paced(const List* units, bool on) { // every order for places comes by here
    PacesNew();
    if (!units || !units->at || !units->count) return; for (auto& p : G) if (p.id && In(units, p.id)) Free(p); if (!on) return;
    static DWORD who[256]; int n = 0; float base = 1e9f, road = 1e9f; const Arr a = Active(PLACE);
    for (DWORD i = 0; i < a.count && n < 256; ++i) {
        const DWORD id = a.at[i] ? *(DWORD*)(a.at[i] + 8) : 0; if (!a.at[i] || !In(units, id)) continue; const DWORD h = Mover(id), d = h && *(DWORD*)h == LAND_VT ? *(DWORD*)(h + 4) : 0; if (!d) continue;
        const float v = *(float*)(d + 0x18), r = v * (1 + *(float*)(d + 0x20)); if (!(v > 100 && v < 1e6f && r >= v)) continue; who[n++] = id; if (v < base) base = v; if (r < road) road = r;
    }
    static int said; if (++said <= 30) Log("group speed: %d units, %d, on roads %d\r\n", n, (int)base, (int)road); if (n < 2) return;
    for (int i = 0; i < n; ++i) for (auto& p : G) if (!p.id) { p = {}; p.id = who[i]; p.base = base; p.road = road; p.bonus = *(float*)(*(DWORD*)(Mover(who[i]) + 4) + 0x20); const float* at = (const float*)(Of(a, who[i]) + 0x30); p.x = at[0]; p.y = at[1]; break; }
}
static void Paces(int now) { // in every step
    PacesNew();
    const Arr a = Active(PLACE);
    for (auto& p : G) if (p.id) {
        const DWORD at = Of(a, p.id), h = at ? Mover(p.id) : 0; if (!h || *(DWORD*)h != LAND_VT) { p.id = 0; continue; } if (!p.since) p.since = now ? now : 1; if (now - p.since > 25 && !*(DWORD*)(h + 0x164)) { Free(p); continue; } // it has arrived
        const float *q = (const float*)(at + 0x30), dx = q[0] - p.x, dy = q[1] - p.y, v = Root(dx * dx + dy * dy) / STEP; p.x = q[0]; p.y = q[1]; const float most = v > p.base * 1.08f ? p.road / (1 + p.bonus) : p.base; // faster than any of them off the road: it is on one
        const float is = *(float*)(h + 0x160); if (is != p.own) p.wish = is; const float to = p.wish < most ? p.wish : most; if (is != to) SetSpeed(h, to); p.own = *(float*)(h + 0x160);
    }
}
// A truck that takes a crate along (supply.h) drives slower. Its own speed is kept and given back.
static struct Towed { DWORD id; float wish; } g_towed[64];
static void TowPace_(DWORD id, float part) {
    static int seen; const int b = Battle(); if (b != seen) { seen = b; memset(g_towed, 0, sizeof g_towed); } Towed* t = nullptr; for (auto& q : g_towed) if (q.id == id) t = &q; const DWORD h = Unit(id) ? Mover(id) : 0, d = h && *(DWORD*)h == LAND_VT ? *(DWORD*)(h + 4) : 0;
    if (!(part > 0)) { if (t) { if (d) SetSpeed(h, t->wish); t->id = 0; } return; } if (!d) return; const float most = *(float*)(d + 0x18) * part, is = *(float*)(h + 0x160); if (!(most > 100)) return; if (!t) { for (auto& q : g_towed) if (!q.id) { t = &q; break; } if (!t) return; *t = {id, is}; } if (is > most) SetSpeed(h, most);
}
// ---- where units go ---- With Shift held all units of the player show their way; after an order the units that got it show it for four seconds. The way is the one the game's own path search found.
// Reading only: it cannot change a battle.
struct Trace { int n; float p[38][2], root[2]; BYTE kind[38]; }; // root: where the first part began before the unit used some of it up
// Orders that wait behind the current one (Shift) are not read from the game: every order for a place comes by TakePlace, so they are written down there, for the own units only.
struct Line { DWORD id; int n; float p[9][2]; BYTE kind[9], now; int at; }; static const BYTE GO = 6, FAST = 7, ATTACK = 8, BACK = 9; /* colours */ static Line L_[1024]; static int g_step;
static void Told(DWORD id, const float* a, bool fire);
static void Queued(const List* units, const List* targets, const float* a, DWORD how) { // how: +1 straight there (0: by road), +4 behind the others, +0x10 the kind: 4 Move, 6 Attack, 0x12 MoveAndAttack, 0x1b Reverse, 0x27 the game finds out
    const bool behind = how && *(const BYTE*)(how + 4); const DWORD what = how ? *(const DWORD*)(how + 0x10) : 0x27; BYTE kind = what == 4 && !*(const BYTE*)(how + 1) ? FAST : what == 6 || what == 0x12 ? ATTACK : what == 0x1b ? BACK : GO;
    const bool place = (a[0] != 0 || a[1] != 0) /* 0, 0: an order without a place, like the one to unload that follows the click */ && a[0] > -4e6f && a[0] < 4e6f && a[1] > -4e6f && a[1] < 4e6f; if (!units || !units->at || !units->count || (!place && behind)) return; const DWORD me = *(DWORD*)(*(DWORD*)WORLD + 0x64); const Arr p = Active(PLACE);
    if (targets && targets->at && targets->count && targets->count < 512) for (DWORD i = 0; i < p.count; ++i) { const DWORD id = p.at[i] ? *(DWORD*)(p.at[i] + 8) : 0, u = p.at[i] ? Unit(id) : 0; if (u && In(targets, id)) { if (Side(Player(u)) != Side(me)) kind = ATTACK; break; } }
    static int said; if (++said <= 20) Log("order: kind %x, %s%s\r\n", what, how && !*(const BYTE*)(how + 1) ? "by road" : "straight", behind ? ", behind the others" : "");
    for (DWORD i = 0; i < p.count; ++i) { const DWORD id = p.at[i] ? *(DWORD*)(p.at[i] + 8) : 0, u = p.at[i] ? Unit(id) : 0; if (!u || Player(u) != me || !In(units, id)) continue; Line& l = L_[(id & 0xffff) % 1024]; if (l.id != id + 1 || !behind) { l.id = id + 1; l.n = 0; l.now = kind; } if (place && l.n < 9) { l.kind[l.n] = kind; l.p[l.n][0] = a[0]; l.p[l.n++][1] = a[1]; } l.at = g_step ? g_step : 1; if (!behind) Told(id, a, place && what != 4 && what != 0x1b); }
}
static int Next(Line& l, float ex, float ey) { // which of the places is this way for? Those before it are done
    int best = -1; float close = 6e4f * 6e4f; for (int i = 0; i < l.n; ++i) { const float x = l.p[i][0] - ex, y = l.p[i][1] - ey, e = x * x + y * y; if (e < close) { close = e; best = i; } }
    if (best > 0) { l.n -= best; memmove(l.p, l.p + best, sizeof l.p[0] * l.n); memmove(l.kind, l.kind + best, l.n); } return best;
} static Trace g_trace[64]; static int g_traces; static volatile bool g_shift;
static void Thin(const float (*from)[2], int n, Trace& t) { // keeps the bends
    for (float loose = 1500;; loose *= 2) { t.n = 0; int a = 0; memcpy(t.p[t.n++], from[0], 8); bool full = false;
        while (a < n - 1) { int b = a + 1; for (int c = a + 2; c < n; ++c) { const float x = from[c][0] - from[a][0], y = from[c][1] - from[a][1], l = Root(x * x + y * y) + 1; bool near_ = true; for (int k = a + 1; k < c && near_; ++k) { const float e = ((from[k][0] - from[a][0]) * y - (from[k][1] - from[a][1]) * x) / l; near_ = e < loose && e > -loose; } if (!near_) break; b = c; }
            if (t.n >= 30) { full = true; break; } memcpy(t.p[t.n++], from[b], 8); a = b; }
        if (!full || loose > 1e6f) return; }
}
struct Kept { DWORD id, list, k; int at; Trace way; }; static Kept K_[1024];
static float Abs_(float v) { return v < 0 ? -v : v; } static float Off(const float* a, const float* b) { const float x = a[0] - b[0], y = a[1] - b[1]; return x * x + y * y; }
static float Along_(const Kept& m, const float* q, float* on, int& seg, bool whole = false) { // the closest place on the way, from the piece on where the unit was last. Returns the distance, squared
    float best = 1e18f; seg = m.at; const Trace& t = m.way; for (int i = whole ? 0 : m.at; i + 1 < t.n && (whole || i < m.at + 4); ++i) {
        const float x = t.p[i + 1][0] - t.p[i][0], y = t.p[i + 1][1] - t.p[i][1], l = x * x + y * y; float f = l > 1 ? ((q[0] - t.p[i][0]) * x + (q[1] - t.p[i][1]) * y) / l : 0; f = f < 0 ? 0 : f > 1 ? 1 : f; const float o[2] = {t.p[i][0] + x * f, t.p[i][1] + y * f}, e = Off(o, q); if (e < best) { best = e; seg = i; on[0] = o[0]; on[1] = o[1]; } }
    return best;
}
static void Traces(int now) { // in every step
    static struct { DWORD id; float x, y; int at; } W_[1024]; static int last; static DWORD world; const DWORD w = *(DWORD*)WORLD, me = *(DWORD*)(w + 0x64); if (now < last || w != world) memset(W_, 0, sizeof W_), memset(L_, 0, sizeof L_), memset(K_, 0, sizeof K_); last = g_step = now; world = w;
    static Trace fresh[64]; int n = 0; const Arr p = Active(PLACE); const bool all = g_shift;
    for (DWORD i = 0; i < p.count; ++i) {
        const DWORD at = p.at[i], id = at ? *(DWORD*)(at + 8) : 0, u = at ? Unit(id) : 0; if (!u || Player(u) != me) continue; const DWORD h = Mover(id), vt = h ? *(DWORD*)h : 0; if (vt != LAND_VT && vt != HELI_VT) continue;
        float goal[2]; const DWORD plane = vt == HELI_VT ? CargoWay(id, goal, nullptr, 0) : 0; const DWORD t = plane == 1 ? 0 : plane ? plane : *(DWORD*)(h + (vt == LAND_VT ? 0x164 : 0x1bc)); /* our own planes fly their own way (1: none now) */ auto& was = W_[(id & 0xffff) % 1024]; if (was.id != id + 1) { was = {}; was.id = id + 1; } if (!t) { was.x = was.y = 0; continue; } // + 1: unit 0 exists
        static float way[402][2]; int c = 0; const float* q = (const float*)(at + 0x30); way[c][0] = q[0]; way[c++][1] = q[1]; DWORD list, k;
        if (vt == LAND_VT) {
            const DWORD kind = *(DWORD*)t; if (kind != 0x19a5e1cu && kind != 0x19a5dd8u && kind != 0x19a5d50u && kind != 0x19a5d94u) continue; list = *(DWORD*)(t + 0x94); k = *(DWORD*)(t + 0x98); if (!list || !k || k > 4000) continue;
        } else if (plane) { list = plane; k = 1; }
        else { list = *(DWORD*)(t + 0x20); k = *(DWORD*)(t + 0x24); if (!list || !k || k > 400) continue; }
        auto spot = [&](DWORD j) { return plane ? goal : vt == LAND_VT ? (const float*)(list + 32 * j + 0xc) : (const float*)(list + 12 * j); }; const float ex = spot(k - 1)[0], ey = spot(k - 1)[1]; if (!(ex > -4e6f && ex < 4e6f && ey > -4e6f && ey < 4e6f)) continue;
        Kept& m = K_[(id & 0xffff) % 1024]; bool same = m.id == id + 1 && m.way.n > 1 && Abs_(m.way.p[m.way.n - 1][0] - ex) < 100 && Abs_(m.way.p[m.way.n - 1][1] - ey) < 100; int seg = 0; float on[2];
        if (same) same = Along_(m, q, on, seg) < 9000.0f * 9000.0f; // it goes around something: look again
        if (same && plane) same = m.list == list; else if (same && (m.list != list || m.k != k)) { for (DWORD j = 0; j < k && same; j += k / 24 + 1) { float o[2]; int g; if (Off(q, spot(j)) > 4000.0f * 4000.0f) same = Along_(m, spot(j), o, g, true) < 5000.0f * 5000.0f; } if (same) { m.list = list; m.k = k; } } // the game has made it again, but it is the same way
        if (!same) {
            DWORD from = 0; if (vt == LAND_VT) { float close = 1e18f; for (DWORD j = 0; j < k; ++j) { const float e = Off(spot(j), q); if (e <= close) { close = e; from = j; } } if (from + 1 < k) ++from; } // where on its way is it?
            const DWORD skip = (k - from) / 380 + 1; bool good = true; if (plane) { static float fly[400][2]; DWORD n2 = CargoWay(id, goal, fly, 400); for (DWORD j = 0; j < n2 && c < 400; ++j) { way[c][0] = fly[j][0]; way[c++][1] = fly[j][1]; } } else for (DWORD j = from; j < k && c < 400; j += skip) { const float* s = spot(j); good = good && s[0] > -4e6f && s[0] < 4e6f && s[1] > -4e6f && s[1] < 4e6f; way[c][0] = s[0]; way[c++][1] = s[1]; } way[c][0] = ex; way[c++][1] = ey; if (!good) continue;
            m.id = id + 1; m.list = list; m.k = k; m.at = 0; Thin(way, c, m.way); if (m.way.n < 2) { m.id = 0; continue; } Along_(m, q, on, seg);
        }
        m.at = seg;
        const float x = ex - was.x, y = ey - was.y; if (x * x + y * y > 4e6f) { was.at = now ? now : 1; was.x = ex; was.y = ey; } Line& l = L_[(id & 0xffff) % 1024]; const bool waits = l.id == id + 1 && l.n > 0; const float end[2] = {ex, ey}; if (Off(end, q) < 3000.0f * 3000.0f && !(waits && l.n > 1)) continue;
        if (n >= 64 || !(all || (was.at && now - was.at < 20) || (waits && l.at && now - l.at < 20))) continue; Trace& t2 = fresh[n++]; t2.n = 0; memcpy(t2.root, m.way.p[seg], 8); memcpy(t2.p[t2.n++], on, 8); for (int j = seg + 1; j < m.way.n; ++j) memcpy(t2.p[t2.n++], m.way.p[j], 8);
        const bool known = waits && Next(l, ex, ey) >= 0; memset(t2.kind, known ? l.kind[0] : l.id == id + 1 ? l.now : GO, sizeof t2.kind);
        if (known) { const float ox = ex - l.p[0][0], oy = ey - l.p[0][1]; for (int j = 1; j < l.n && t2.n < 38; ++j) { t2.kind[t2.n - 1] = l.kind[j]; t2.p[t2.n][0] = l.p[j][0] + ox; t2.p[t2.n++][1] = l.p[j][1] + oy; } } // each unit keeps its place in the group
    }
    EnterCriticalSection(&g_cs); memcpy(g_trace, fresh, sizeof(Trace) * n); g_traces = n; LeaveCriticalSection(&g_cs); static int said; if (n && ++said == 1) Log("ways: shown\r\n");
}
// ---- where guns fire ---- A mortar, howitzer or rocket launcher that was told to fire at a place stands still, so it has no way to show. A red line goes to its target, with the attack marker there: after the order for
// four seconds, with Shift, and as long as the unit is selected. The order is only believed when a turret of the unit really turns to that place, so it does not matter what kind of order it was.
struct Shot { DWORD id; float p[2]; int at; bool aims; }; static Shot Shot_[1024]; struct Fire { DWORD name[2]; float from[2], to[2]; bool now; }; static Fire g_fire[96]; static int g_fires; static DWORD g_fire_world;
static void Told(DWORD id, const float* a, bool fire) { Shot& f = Shot_[(id & 0xffff) % 1024]; f = {}; if (!fire) return; f.id = id + 1; f.p[0] = a[0]; f.p[1] = a[1]; f.at = g_step ? g_step : 1; }
static bool AimsAt(DWORD m, const float* p) { // does one of its indirect guns (kind 1, TirIndirect) point there?
    const DWORD* t = *(const DWORD**)(m + 0x20); for (DWORD i = 0, c = *(DWORD*)(m + 0x24); t && i < c && i < 16; ++i) { const float* q = (const float*)(t[i] + 0xc0); if (Off(q, p) > 20000.0f * 20000.0f) continue;
        for (DWORD k = 0, at = *(DWORD*)(t[i] + 0x20), e = *(DWORD*)(t[i] + 0x24); at && k < e && k < 16; ++k, at += 0x70) { const DWORD d = *(DWORD*)(at + 0x14), a = d ? *(DWORD*)(d + 0xc) : 0; if (a && *(DWORD*)(a + 0xec) == 1 && *(BYTE*)(a + 0xf1)) return true; } }
    return false;
}
static void Fires_(int now) { // in every step
    static int last; static DWORD world; const DWORD w = *(DWORD*)WORLD, me = *(DWORD*)(w + 0x64); if (now < last || w != world) memset(Shot_, 0, sizeof Shot_); last = now; world = w; static Fire fresh[96]; int n = 0; const Arr g = Active(0x208), p = Active(PLACE), c = Active(COMPANY); const bool all = g_shift;
    for (DWORD i = 0; i < g.count && n < 96; ++i) { const DWORD m = g.at[i]; if (!m || *(DWORD*)m != 0x19bf3a8u) continue; const DWORD id = *(DWORD*)(m + 8); Shot& f = Shot_[(id & 0xffff) % 1024]; if (f.id != id + 1) continue; const DWORD at = Of(p, id), u = at ? Unit(id) : 0; if (!u || Player(u) != me || Wreck(u, at)) { f.id = 0; continue; }
        const bool aims = AimsAt(m, f.p); if (aims && !f.aims) { f.aims = true; f.at = now; static int said; if (++said <= 20) Log("fire order: unit %08x aims at %d,%d\r\n", id, (int)f.p[0], (int)f.p[1]); } if (!aims) { if (f.aims || now - f.at > 150) f.id = 0; continue; } // it has another target, or it was no order to fire
        const DWORD k = Of(c, id); Fire& o = fresh[n++]; o.name[0] = Named2(id); o.name[1] = k ? Named2(*(DWORD*)(k + 0x10)) : 0; memcpy(o.from, (const void*)(at + 0x30), 8); memcpy(o.to, f.p, 8); o.now = all || now - f.at < 20; }
    EnterCriticalSection(&g_cs); memcpy(g_fire, fresh, sizeof(Fire) * n); g_fires = n; g_fire_world = w; LeaveCriticalSection(&g_cs);
}
static DWORD g_picked[128]; static int g_picks;
static void Picked_() { g_picks = 0; if (!g_fires || !g_view || g_view_world != *(DWORD*)WORLD) return; const Ids* l = Selected(g_view); if (l && l->at) for (DWORD i = 0; i < l->count && g_picks < 128; ++i) if (l->at[i]) g_picked[g_picks++] = l->at[i]; } // interface thread, before the lock
static void PaintFires(Leg* l, int& n) { // interface thread, inside the lock
    if (g_fire_world != *(DWORD*)WORLD) return; for (int i = 0; i < g_fires; ++i) { const Fire& f = g_fire[i]; bool on = f.now; for (int k = 0; k < g_picks && !on; ++k) on = g_picked[k] == f.name[0] || g_picked[k] == f.name[1]; if (!on) continue;
        Show s = {}; s.kind = 4; s.n = 2; memcpy(s.p[0], f.from, 8); memcpy(s.p[1], f.to, 8); for (int k = 0; k < i && !s.open; ++k) s.open = g_fire[k].to[0] == f.to[0] && g_fire[k].to[1] == f.to[1]; Legs(s, l, n); } // one marker for a whole battery
}
// ---- the button above the orders ---- four pictures: off, on, and both under the mouse
static float g_button[4]; static DWORD g_button_at;
// While the game waits for a click ("issue order") it puts its order buttons away. Ours has to go with them: is there a visible button of about this size in this row, left of ours?
static bool Neighbour(DWORD o, const float* me, DWORD mine, int deep, int& budget) {
    DWORD c = 0, of, next; if (deep > 9 || !Rd(o + 0x58, &c, 4)) return false;
    for (int i = 0; c && c != o + 0x54 && i < 200 && budget > 0; ++i, c = next) {
        if (!Rd(c, &of, 4) || of != o + 0x54 || !Rd(c + 4, &next, 4)) return false; const DWORD k = c - 8; BYTE flag; float r[4]; --budget; if (k == mine || !Rd(k + 0x26, &flag, 1) || !(flag & 1)) continue;
        if ((flag & 8) && Rd(k + 0x14, r, 16)) { const float h = me[3] - me[1], w = me[2] - me[0], y = (r[1] + r[3] - me[1] - me[3]) / 2, ratio = (r[2] - r[0]) / (w > 1 ? w : 1), tall = (r[3] - r[1]) / (h > 1 ? h : 1); if (y < h * 0.4f && y > -h * 0.4f && ratio > 0.7f && ratio < 1.4f && tall > 0.6f && tall < 1.5f && r[2] < me[0] + 12 && r[0] > me[0] - 2.6f * w) return true; }
        if (Neighbour(k, me, mine, deep + 1, budget)) return true;
    }
    return false;
}
static bool Orders(DWORD o) { // never seen at all: the game is not as expected, the button stays
    static DWORD at; static bool now_, ever; const DWORD t = GetTickCount(); if (t - at < 50) return now_ || !ever; at = t; if (!(*(BYTE*)(o + 0x26) & 8)) return now_ || !ever;
    DWORD up = o, link; now_ = false; for (int i = 0; i < 4 && !now_; ++i) { if (!Rd(up + 8, &link, 4) || !link) break; const DWORD below = up; up = link - 0x54; int budget = 1500; now_ = Neighbour(up, (const float*)(o + 0x14), i ? below : o, 0, budget); }
    if (now_ && !ever) { ever = true; Log("group speed: the order buttons are found\r\n"); } return now_ || !ever;
}
static bool GroupPanel_(DWORD o, bool& draw) { // interface thread; false: not our button
    const float* f = (const float*)(o + 0x84); if (f[0] != -28.5625f || f[1] != -163.5f) { f = (const float*)(o + 0x1c); if (f[0] != -28.5625f || f[1] != -163.5f) return false; } draw = *(DWORD*)WORLD && *(DWORD*)CLOCK; if (!draw) return true;
    DWORD kid[5]; int n = 0; for (DWORD c = *(DWORD*)(o + 0x58); c && c != o + 0x54 && n < 5; c = *(DWORD*)(c + 4)) kid[n++] = c - 8; if (n != 4) { draw = false; return true; }
    if (!Orders(o)) { g_button_at = 0; for (int i = 0; i < 4; ++i) *(volatile BYTE*)(kid[i] + 0x26) &= 0xfe; return true; } // drawn without a picture, so that it keeps its place
    bool over = false; if (*(BYTE*)(o + 0x26) & 8) { memcpy(g_button, (const void*)(o + 0x14), 16); g_button_at = GetTickCount(); HWND w = GetForegroundWindow(); DWORD pid = 0; POINT p; GetWindowThreadProcessId(w, &pid); over = pid == GetCurrentProcessId() && GetCursorPos(&p) && ScreenToClient(w, &p) && p.x >= g_button[0] && p.x < g_button[2] && p.y >= g_button[1] && p.y < g_button[3]; }
    const int look = (g_group_on ? 1 : 0) + (over ? 2 : 0); for (int i = 0; i < 4; ++i) { volatile BYTE* v = (BYTE*)(kid[3 - i] + 0x26); if (i == look) *v |= 1; else *v &= 0xfe; } static bool said; if (!said) { said = true; Log("group speed: button at %d,%d to %d,%d\r\n", (int)g_button[0], (int)g_button[1], (int)g_button[2], (int)g_button[3]); } return true;
}
static void GroupClick_(POINT p) { if (!g_button_at || GetTickCount() - g_button_at > 300 || p.x < g_button[0] || p.x >= g_button[2] || p.y < g_button[1] || p.y >= g_button[3]) return; g_group_on = !g_group_on; Log("group speed: %s\r\n", g_group_on ? "on" : "off"); }
static void PaceKey_() { if (!g_button_at || GetTickCount() - g_button_at > 300) return; g_group_on = !g_group_on; Log("group speed: %s, by key\r\n", g_group_on ? "on" : "off"); } // only while its button is on the screen
static void GroupOrder(DWORD* at) { // a move order leaves the interface
    const bool hasty = HastyOn(), move = at[0] == 0xbd7945u, group = g_group_on && move; if (!move && !hasty) return; float a[2], b[2]; if (!Rd(at[3], a, 8) || !Rd(at[4], b, 8) || !(a[0] > -4e6f && a[0] < 4e6f && a[1] > -4e6f && a[1] < 4e6f)) return; static int said; if (++said <= 12) Log("order: place %d,%d, second %d,%d, type %d\r\n", (int)a[0], (int)a[1], (int)b[0], (int)b[1], (int)at[6]);
    if ((!group && !hasty) || (b[0] > 1e7f && b[0] < 1e8f)) return; /* a landing direction */ const float x = b[0] - a[0], y = b[1] - a[1]; if (b[0] > -4e6f && b[0] < 4e6f && b[1] > -4e6f && b[1] < 4e6f && x * x + y * y > 3000.0f * 3000.0f) return; /* a line of units needs its second point */ static float mark[2]; Pack(mark, PACE, (hasty ? 1 : 0) | (group ? 0 : 2), 0); at[4] = (DWORD)mark;
}
static void PaintWays(Leg* l, int& n) { // interface thread, inside the lock
    g_shift = GetAsyncKeyState(VK_SHIFT) < 0; static float w[64][4]; const int c = DeployLines(w, 64); for (int i = 0; i < g_traces + c; ++i) { Trace t; if (i < g_traces) t = g_trace[i]; else { t.n = 2; memcpy(t.p, w[i - g_traces], 16); memcpy(t.root, t.p, 8); t.kind[0] = FAST; } for (int k = 0; k + 1 < t.n; ++k) {
        const float *a = k ? t.p[k] : t.root, *b = t.p[k + 1], *from = t.p[k], dx = a[0] - b[0], dy = a[1] - b[1], len = Root(dx * dx + dy * dy), left = Root(Off(from, b)), CUT = 75000; if (left < 1) continue; // cut from the far end on, so that the cuts stay where they are while the unit comes closer
        for (int j = 0; CUT * j < left && n < PIECES; ++j) { const float f = CUT * j / len, g = CUT * (j + 1) / len; const bool last = CUT * (j + 1) >= left; l[n++] = {{last ? from[0] : b[0] + dx * g, last ? from[1] : b[1] + dy * g}, {b[0] + dx * f, b[1] + dy * f}, t.kind[k]}; } } }
}
