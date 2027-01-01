// Supplies in a cargo plane (part of cargo.cpp). cargo.txt: crate <unit> <supplies in it>, one line for each side (the crate of the side the plane belongs to is taken). Without that line none of this runs.
// Loading: a supply truck (or supply helicopter) of the same player that stands next to a plane on the ground gives its supplies to it, its bar gets shorter. 1000 take one slot of the hold.
// Dropping: "Unload" and a place in the air, as for paratroopers: the supplies leave in crates with a parachute. Where one comes down a unit of the mod appears, with the supplies in it. It is made by
// the game's own function for a bought unit (0xc0a330), called with an order that is filled in here: it costs nothing, needs no card and comes from the same numbers in the same step on every computer.
static const DWORD SUPPLY = 0x1b0, SUPPLY_VT = 0x19b9f60u, SET_SUPPLY = 0xcf40c0u, ORDER_VT = 0x19aea80u, NAME_FN = 0xc0bf30u, CREATE_FN = 0xc0a330u; static const int BAR = 1000, FLOW = 40; // 40 in each step: 1000 in five seconds
static struct Stock { DWORD unit, name; int amount; } g_stock[64]; static struct Crate { int at, amount; float x, y; DWORD player, kind; } g_crate[64]; static int g_crates; static struct Fresh { DWORD id, name; int amount, tries; } g_newborn[32]; static int g_newborns;
static DWORD g_crate_kind[2]; static int g_crate_holds, g_crate_names; static char g_crate_name[2][64];
static Stock* StockOf(DWORD plane, bool make) {
    if (!g_crate_holds) return nullptr; const DWORD name = NetName(plane); if (!name) return nullptr; for (auto& s : g_stock) if (s.unit == plane && s.name == name) return &s; if (!make) return nullptr;
    for (auto& s : g_stock) if (!s.name || !s.amount || NetName(s.unit) != s.name) { s = {plane, name, 0}; return &s; } return nullptr;
}
static int Bars(DWORD plane) { const Stock* s = StockOf(plane, false); return s ? (s->amount + BAR - 1) / BAR : 0; }
static bool IsCrate(DWORD kind) { return kind && (kind == g_crate_kind[0] || kind == g_crate_kind[1]); }
static bool CrateKinds() {
    for (int i = 0; i < g_crate_names; ++i) if (!g_crate_kind[i]) { char path[128]; snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", g_crate_name[i]); g_crate_kind[i] = FindObject(path); static int said; if (!g_crate_kind[i] && ++said <= 4) Log("supplies: no unit %s in the mod\r\n", g_crate_name[i]); }
    return g_crate_kind[0] || g_crate_kind[1];
}
static DWORD CrateFor(DWORD plane) { const DWORD u = UnitAt(plane), kind = u ? *(DWORD*)(u + 0xdc) : 0; if (kind) for (DWORD c : g_crate_kind) if (c && *(DWORD*)(c + 0x88) == *(DWORD*)(kind + 0x88)) return c; return g_crate_kind[0] ? g_crate_kind[0] : g_crate_kind[1]; }
static DWORD SupplyOf(DWORD id) { const DWORD m = In(All(SUPPLY), id); return m && *(DWORD*)m == SUPPLY_VT ? m : 0; }
static int Carried(DWORD id) { const DWORD m = SupplyOf(id); if (!m || !(*(float*)(m + 0x18) >= 1) || *(float*)(m + 0x14) > 7000) return 0; return ((int)*(float*)(m + 0x18) + BAR - 1) / BAR; }
static void SetSupply(DWORD m, float amount) { DWORD info[7]; memcpy(info, (const void*)(m + 0x10), sizeof info); memcpy(info + 2, &amount, 4); ((void (__fastcall*)(DWORD, void*, const DWORD*))SET_SUPPLY)(m, nullptr, info); }
static DWORD OwnerOf(DWORD id) { const DWORD u = UnitAt(id); return u ? ((DWORD (__fastcall*)(DWORD, void*))0xb00700u)(u + 0x24, nullptr) : 0; }
static struct Giver { DWORD unit; int seen, still; float x, y; } g_giver[64];
static void Siphon(int now) { // trucks next to a plane
    const Mods places = All(0xac), supplies = All(SUPPLY); int turn[64], planes = 0; for (int i = 0; i < 64; ++i) if (P[i].o && Real(P[i])) { int k = planes++; while (k && P[turn[k - 1]].name > P[i].name) { turn[k] = turn[k - 1]; --k; } turn[k] = i; } // two planes at one truck: the same one first on every computer
    for (int i = 0; i < planes; ++i) { const Plane& p = P[turn[i]];
        if (!Here(p) || p.mode != GROUND || SupplyOf(p.unit)) continue; /* a plane with supplies of its own gives, it does not take */ const DWORD at = In(places, p.unit), owner = at ? OwnerOf(p.unit) : 0; if (!owner) continue; const float px = *(float*)(at + 0x30), py = *(float*)(at + 0x34);
        DWORD best = 0, best_name = ~0u; for (DWORD i = 0; supplies.at && i < supplies.count; ++i) { // the one with the lowest number in the network, so that all computers take the same
            const DWORD m = supplies.at[i]; if (!m || *(DWORD*)m != SUPPLY_VT) continue; const DWORD id = *(DWORD*)(m + 8); if (const DWORD real = NetName(id); real && real < 0xc0000000u) continue; /* only shown while it is placed, on this computer alone */ const DWORD a = In(places, id), u = UnitAt(id), kind = u ? *(DWORD*)(u + 0xdc) : 0; const float cap = *(float*)(m + 0x14), has = *(float*)(m + 0x18);
            if (!a || !kind || !(has >= 1) || cap > 7000 || id == p.unit || Plane_(id)) continue; /* a base keeps its supplies; a crate that was dropped can be taken again */ const float x = *(float*)(a + 0x30), y = *(float*)(a + 0x34), dx = x - px, dy = y - py; if (dx * dx + dy * dy > DOOR * DOOR || *(float*)(a + 0x38) - Ground(x, y) > 2500 || OwnerOf(id) != owner) continue;
            if (const DWORD l = In(All(LOADED), id); l && Place_(l) != ~0u) continue; Giver* g = nullptr; for (auto& q : g_giver) if (q.unit == id && now - q.seen >= 0 && now - q.seen < 4) g = &q; if (!g) for (auto& q : g_giver) if (!q.unit || now - q.seen < 0 || now - q.seen >= 4) { q = {id, now, 0, x, y}; g = &q; break; } if (!g) continue;
            if (g->seen != now) { if (Abs(g->x - x) + Abs(g->y - y) > 60) { g->still = 0; g->x = x; g->y = y; } else ++g->still; g->seen = now; } if (g->still < 10) continue; const DWORD name = NetName(id); if (name < best_name) { best_name = name; best = m; } // it stands for two seconds
        }
        if (!best) continue; Stock* s = StockOf(p.unit, true); if (!s) continue; const int free_ = (RoomOf(p.unit) - Used(p.unit, ~0u)) * BAR + Bars(p.unit) * BAR - s->amount; int take = (int)*(float*)(best + 0x18); if (take > FLOW) take = FLOW; if (take > free_) take = free_; if (take <= 0) continue;
        if (!s->amount || s->amount / BAR != (s->amount + take) / BAR) if (++g_said <= 3000) Log("supplies: plane %08x takes them from %08x, %d inside\r\n", p.unit, *(DWORD*)(best + 8), s->amount + take); s->amount += take; SetSupply(best, *(float*)(best + 0x18) - take);
    }
}
static void Refill(int now) { // a supply truck or supply helicopter that stands next to a dropped crate of the same player for two seconds takes what is in it
    static struct Taker { DWORD unit; int seen, still; float x, y; } g[64]; const Mods places = All(0xac), supplies = All(SUPPLY); struct Row { DWORD m, id, name, owner; float x, y; }; Row crate[64], truck[96]; int crates = 0, trucks = 0;
    for (DWORD i = 0; supplies.at && i < supplies.count; ++i) { const DWORD m = supplies.at[i]; if (!m || *(DWORD*)m != SUPPLY_VT) continue; const DWORD id = *(DWORD*)(m + 8), real = NetName(id); if (!real || real < 0xc0000000u) continue; const DWORD a = In(places, id), u = UnitAt(id), kind = u ? *(DWORD*)(u + 0xdc) : 0; const float cap = *(float*)(m + 0x14), has = *(float*)(m + 0x18);
        if (!a || !kind || cap > 7000 || Plane_(id)) continue; const bool box = IsCrate(kind); if (box ? !(has >= 1) || crates >= 64 : !(cap - has >= 1) || trucks >= 96) continue; if (const DWORD l = In(All(LOADED), id); l && Place_(l) != ~0u) continue; Row r = {m, id, real, OwnerOf(id), *(float*)(a + 0x30), *(float*)(a + 0x34)}; if (!r.owner || (!box && *(float*)(a + 0x38) - Ground(r.x, r.y) > 2500)) continue;
        Row* const to = box ? crate : truck; int& n = box ? crates : trucks, k = n++; while (k && to[k - 1].name > r.name) { to[k] = to[k - 1]; --k; } to[k] = r; } // in the order of their numbers in the network: the same on every computer
    if (!crates) return;
    for (int t = 0; t < trucks; ++t) { Row& q = truck[t]; Taker* w = nullptr; for (auto& x : g) if (x.unit == q.id && now - x.seen >= 0 && now - x.seen < 4) w = &x; if (!w) for (auto& x : g) if (!x.unit || now - x.seen < 0 || now - x.seen >= 4) { x = {q.id, now, 0, q.x, q.y}; w = &x; break; } if (!w) continue;
        if (Abs(w->x - q.x) + Abs(w->y - q.y) > 60) { w->still = 0; w->x = q.x; w->y = q.y; } else ++w->still; w->seen = now; if (w->still < 10) continue;
        for (int c = 0; c < crates; ++c) { Row& b = crate[c]; const float dx = b.x - q.x, dy = b.y - q.y; if (b.owner != q.owner || dx * dx + dy * dy > DOOR * DOOR) continue; const int has = (int)*(float*)(b.m + 0x18), room = (int)(*(float*)(q.m + 0x14) - *(float*)(q.m + 0x18)); int take = has < room ? has : room; if (take > FLOW) take = FLOW; if (take <= 0) continue;
            if (w->still == 10) if (++g_said <= 3000) Log("supplies: %08x takes them from crate %08x\r\n", q.id, b.id); SetSupply(b.m, *(float*)(b.m + 0x18) - take); SetSupply(q.m, *(float*)(q.m + 0x18) + take); break; }
    }
}
// An empty crate goes away: the two calls with which the game itself takes a wreck off the map when its time is over (0xc86f4e).
static const DWORD GONE_FN = 0xc881a0u, TAKE_FN = 0xa75d30u; static struct Husk { DWORD id, name; int since; } g_empties[64];
static void TakeAway(DWORD id) { const DWORD u = UnitAt(id); if (!u) return; ((void (__cdecl*)(DWORD*, DWORD*, DWORD, DWORD))GONE_FN)(&id, &id, 1, 1); if (const DWORD still = UnitAt(id)) ((void (__fastcall*)(DWORD, void*))TAKE_FN)(still, nullptr); }
static void Sweep(int now) { // in the order of the numbers in the network
    const Mods supplies = All(SUPPLY); struct Row { DWORD id, name; } row[64]; int n = 0; for (DWORD i = 0; supplies.at && i < supplies.count && n < 64; ++i) { const DWORD m = supplies.at[i]; if (!m || *(DWORD*)m != SUPPLY_VT || *(float*)(m + 0x18) >= 1) continue; const DWORD id = *(DWORD*)(m + 8), name = NetName(id), u = UnitAt(id); if (!name || !u || !IsCrate(*(DWORD*)(u + 0xdc))) continue; bool fresh = false; for (int k = 0; k < g_newborns; ++k) { const Units q = Of(g_newborn[k].id); fresh = fresh || g_newborn[k].id == id || (q.count && q.at[0] == id); } if (fresh) continue; int k = n++; while (k && row[k - 1].name > name) { row[k] = row[k - 1]; --k; } row[k] = {id, name}; }
    for (auto& e : g_empties) { bool there = false; for (int i = 0; i < n; ++i) there = there || (row[i].id == e.id && row[i].name == e.name); if (!there) e = {}; }
    for (int i = 0; i < n; ++i) { Husk* w = nullptr; for (auto& e : g_empties) if (e.id == row[i].id && e.name == row[i].name && e.since) w = &e; if (!w) { for (auto& e : g_empties) if (!e.since) { e = {row[i].id, row[i].name, now}; break; } continue; } if (now - w->since < 15) continue; *w = {}; if (++g_said <= 3000) Log("supplies: crate %08x is empty and goes\r\n", row[i].id); TakeAway(row[i].id); }
}
static DWORD MakeUnit(DWORD kind, DWORD player, float x, float y) { // as if the player had bought it, at this place. Returns its number or ~0
    alignas(16) BYTE o[0xc0] = {}; *(DWORD*)o = ORDER_VT; *(DWORD*)(o + 8) = player; *(DWORD*)(o + 0xc) = kind; *(int*)(o + 0x18) = 0; float* at = (float*)(o + 0x1c); at[0] = x; at[1] = y; at[2] = Ground(x, y); *(DWORD*)(o + 0x70) = 1; *(DWORD*)(o + 0x74) = 1; *(DWORD*)(o + 0x88) = 1; o[0x96] = 1;
    const DWORD list = ((DWORD (__fastcall*)(void*, void*))NAME_FN)(o, nullptr); if (!list) return ~0u; const DWORD number = ++*(DWORD*)(list + 0x20); DWORD id = ~0u; ((DWORD (__fastcall*)(void*, void*, DWORD, DWORD, DWORD, DWORD*))CREATE_FN)(o, nullptr, number, 0, 0, &id); return id; /* it returns the drive to the first place, and with 0 at +0x90 there is none: only the number says whether it worked */
}
// A bought unit is there from the first step on, but without a model and a name until the drive that brings it is over: the end of the drive (0xbd9da0) tells the units and their company that they are in the battle now.
// A crate has no drive, so it is told here.
static void Live(DWORD company) {
    const Units u = Of(company); DWORD all[17]; int n = 0; for (int i = 0; i < u.count && n < 16; ++i) all[n++] = u.at[i]; all[n++] = company;
    for (int i = 0; i < n; ++i) { ((void (__cdecl*)(const DWORD*, DWORD, DWORD))0xafe7f0u)(&all[i], 2, 0); ((void (__cdecl*)(const DWORD*, DWORD))0xa948e0u)(&all[i], 0); }
}
// Moving a crate: a supply truck that is full itself and stands next to an own crate for two seconds takes the whole crate along, slower than usual. Where it stops next (at its goal, or because its order was broken off) it puts the crate down again.
// A truck with room in it only takes what is inside, see Refill. No order of its own: everything follows from where the units stand, the same on every computer. If the truck is lost, the crate stays where it was.
static const float TOW_AWAY = 12000, TOW_PACE = 0.6f; static struct Tow { DWORD unit, name, kind, owner; int amount, still, seen; float x, y, from[2]; } g_tow[32];
static bool Towing(DWORD id) { for (const auto& t : g_tow) if (t.name && t.unit == id) return true; return false; }
static void PutDown(Tow& t, int now) { if (g_crates < 64) g_crate[g_crates++] = {now, t.amount, t.x + 1800, t.y, t.owner, t.kind}; if (++g_said <= 3000) Log("supplies: %08x puts a crate with %d down\r\n", t.unit, t.amount); TowPace(t.unit, 0); t = {}; }
static void Tows(int now) {
    const Mods places = All(0xac), supplies = All(SUPPLY); for (auto& t : g_tow) if (t.name) { const DWORD a = NetName(t.unit) == t.name ? In(places, t.unit) : 0; if (!a) { PutDown(t, now); continue; } const float x = *(float*)(a + 0x30), y = *(float*)(a + 0x34); if (Abs(t.x - x) + Abs(t.y - y) > 60) { t.still = 0; t.x = x; t.y = y; } else ++t.still; TowPace(t.unit, TOW_PACE);
        const float dx = x - t.from[0], dy = y - t.from[1]; if (t.still >= 8 && dx * dx + dy * dy > TOW_AWAY * TOW_AWAY) PutDown(t, now); }
    static struct { DWORD unit; int seen, still; float x, y; } g[64]; struct Row { DWORD m, id, name, owner, kind; float x, y; }; Row crate[64], truck[64]; int crates = 0, trucks = 0;
    for (DWORD i = 0; supplies.at && i < supplies.count; ++i) { const DWORD m = supplies.at[i]; if (!m || *(DWORD*)m != SUPPLY_VT) continue; const DWORD id = *(DWORD*)(m + 8), name = NetName(id), a = In(places, id), u = UnitAt(id), kind = u ? *(DWORD*)(u + 0xdc) : 0; const float cap = *(float*)(m + 0x14), has = *(float*)(m + 0x18); if (!name || !a || !kind || cap > 7000 || Plane_(id)) continue;
        const bool box = IsCrate(kind); if (box ? !(has >= 1) || crates >= 64 : cap - has >= 1 || trucks >= 64 || Towing(id)) continue; if (const DWORD l = In(All(LOADED), id); l && Place_(l) != ~0u) continue; Row r = {m, id, name, OwnerOf(id), kind, *(float*)(a + 0x30), *(float*)(a + 0x34)}; if (!r.owner || (!box && *(float*)(a + 0x38) - Ground(r.x, r.y) > 2500)) continue;
        Row* const to = box ? crate : truck; int& n = box ? crates : trucks, k = n++; while (k && to[k - 1].name > name) { to[k] = to[k - 1]; --k; } to[k] = r; }
    if (!crates) return; for (int i = 0; i < trucks; ++i) { Row& q = truck[i]; auto* w = &g[0]; bool found = false; for (auto& e : g) if (e.unit == q.id && now - e.seen >= 0 && now - e.seen < 4) { w = &e; found = true; break; } if (!found) for (auto& e : g) if (!e.unit || now - e.seen < 0 || now - e.seen >= 4) { e = {q.id, now, 0, q.x, q.y}; w = &e; found = true; break; } if (!found) continue;
        if (Abs(w->x - q.x) + Abs(w->y - q.y) > 60) { w->still = 0; w->x = q.x; w->y = q.y; } else ++w->still; w->seen = now; if (w->still < 10) continue;
        for (int c = 0; c < crates; ++c) { Row& b = crate[c]; const float dx = b.x - q.x, dy = b.y - q.y; if (!b.id || b.owner != q.owner || dx * dx + dy * dy > DOOR * DOOR) continue; Tow* t = nullptr; for (auto& e : g_tow) if (!e.name) { t = &e; break; } if (!t) break; bool mine = false; for (int k = 0; k < g_newborns; ++k) { const Units nu = Of(g_newborn[k].id); mine = mine || (nu.count && nu.at[0] == b.id); } if (mine) continue;
            *t = {q.id, q.name, b.kind, q.owner, (int)*(float*)(b.m + 0x18), 0, now, q.x, q.y, {q.x, q.y}}; if (++g_said <= 3000) Log("supplies: %08x is full and takes crate %08x along, %d inside\r\n", q.id, b.id, t->amount); TakeAway(b.id); b.id = 0; break; } }
}
static void SupplyStep(int now) {
    static int battle; if (const int b = Battle(); b != battle) { battle = b; memset(g_tow, 0, sizeof g_tow); memset(g_empties, 0, sizeof g_empties); } // nothing of an earlier battle
    if (!g_crate_holds || !CrateKinds()) return; Siphon(now); Refill(now); Sweep(now); Tows(now);
    for (int i = 0; i < g_newborns; ++i) { Fresh& f = g_newborn[i]; const Units u = Of(f.id); const DWORD unit = u.count ? u.at[0] : f.id, m = SupplyOf(unit); if (m) SetSupply(m, (float)f.amount); if (m && u.count) Live(f.id); if (m || ++f.tries > 10) { if (++g_said <= 3000) Log("supplies: crate %08x has %d%s\r\n", unit, f.amount, m ? "" : ", but no place for them"); g_newborn[i--] = g_newborn[--g_newborns]; } }
    for (int i = 0; i < g_crates; ++i) if (now >= g_crate[i].at) { const Crate c = g_crate[i]; for (int k = i; k + 1 < g_crates; ++k) g_crate[k] = g_crate[k + 1]; --g_crates; --i; const DWORD id = MakeUnit(c.kind, c.player, c.x, c.y); if (++g_said <= 3000) Log("supplies: crate with %d is down at %d,%d, unit %08x\r\n", c.amount, (int)c.x, (int)c.y, id);
        if (id != ~0u && g_newborns < 32) g_newborn[g_newborns++] = {id, NetName(id), c.amount, 0}; }
}
static bool CanCrate(DWORD plane) { const Stock* s = StockOf(plane, false); return s && s->amount > 0 && CrateFor(plane); }
static int CratesIn(DWORD plane) { const Stock* s = CanCrate(plane) ? StockOf(plane, false) : nullptr; return s ? (s->amount + g_crate_holds - 1) / g_crate_holds : 0; }
static bool OutCrate(DWORD plane, const float* at, float hx, float hy, int now) {
    Stock* s = CanCrate(plane) ? StockOf(plane, false) : nullptr; const DWORD owner = OwnerOf(plane); if (!s || !owner || g_crates >= 64) return false; const int n = s->amount < g_crate_holds ? s->amount : g_crate_holds; float to[3] = {at[0] + hx * THROWN, at[1] + hy * THROWN, 0}; if (!OnMap(to[0], to[1])) { to[0] = at[0]; to[1] = at[1]; } to[2] = Ground(to[0], to[1]);
    const float over = at[2] - to[2] - OPEN_AT; const int dive = over > DIVE ? (int)(over / DIVE) : 0; g_crate[g_crates++] = {now + FALL_ + dive, n, to[0], to[1], owner, CrateFor(plane)}; s->amount -= n; Chute(at, to, hx, hy, 2, dive); if (++g_said <= 3000) Log("supplies: crate with %d jumps at %d,%d, %d left\r\n", n, (int)at[0], (int)at[1], s->amount); return true;
}
// For the inventory next to the name label: everything inside. to: 0 infantry, 1 vehicle, 2 tank, 3 supplies; size: slots. Returns -1 for a unit that is no such plane.
static BYTE Level(DWORD id) { const DWORD m = SupplyOf(id); if (!m) return 255; const float cap = *(float*)(m + 0x14), has = *(float*)(m + 0x18); if (!(cap > 0)) return 255; const float q = has / cap * 100; return (BYTE)(q < 0 ? 0 : q > 100 ? 100 : q + 0.5f); } // what a supply truck still has, in percent; 255: carries none
static int Kinds(DWORD plane, BYTE* to, BYTE* size, BYTE* full, int most) {
    if (g_slots < 1 || !Plane_(plane) || !In(All(TRANSPORTER), plane)) return -1; /* a plane that carries supplies of its own shows them in its name plate, like a truck */ DWORD in[32]; const int c = Loads(plane, in, 32); int n = 0;
    auto add = [&](DWORD id) { if (n >= most) return; const int s = Bare(id) + Carried(id); const DWORD u = UnitAt(id); size[n] = (BYTE)s; full[n] = Level(id); to[n++] = u && ((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1 ? 0 : s >= 3 ? 2 : 1; };
    for (int i = 0; i < c; ++i) { if (Falling(CompanyOf(in[i]))) continue; add(in[i]); DWORD l[8]; for (int k = 0, m = Loads(in[i], l, 8); k < m; ++k) add(l[k]); } // a vehicle, then who sits in it
    if (const int bars = Bars(plane); bars && n < most) { const Stock* s = StockOf(plane, false); size[n] = (BYTE)bars; full[n] = s ? (BYTE)(s->amount * 100 / (bars * BAR)) : 255; to[n++] = 3; } // supplies, 1000 in each slot
    return n;
}
