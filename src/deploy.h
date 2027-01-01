// Deployment like in newer games (part of cargo.cpp): in the deployment phase a unit may be put anywhere on the map. Outside the own zone that is not where it stands but where it shall go: it waits at
// the free road place of the zone with the shortest drive (helicopters: the closest ground or wood, never a road), and drives off when the battle starts. The order for a new unit travels with the place that was clicked, and every computer
// works out the rest from the map and the units that stand there already, so all come to the same result.
static const DWORD ZONE_FN = 0xa9f500u, ZONE_CALLS[3] = {0xbd9108u, 0xbd920eu, 0xc0d051u}, MAKE_CALL = 0xc08cb7u, MAKE_FN = 0xc0a330u; // "is this place in the zone of that player?": twice under the mouse, once when the order is checked (the computer player keeps to its zone); one unit of an order is made
// g_spot: the places that were given away, in the order of the orders
static struct Dest { DWORD id, player, name; float sx, sy, x, y; int tries; bool flies; } g_dest[256]; static float g_spot[512][2]; static int g_spots; static int g_dests; static DWORD g_dest_world; static bool g_deploy;
static DWORD PhaseManager() { return *(DWORD*)CLOCK ? *(DWORD*)(*(DWORD*)CLOCK + 0x38) : 0; }
static int Phase() { const DWORD m = PhaseManager(); return m ? ((int (__fastcall*)(DWORD, void*))0xaa21c0u)(m, nullptr) : 0; } // 1: deployment, 2: battle
static bool Zone(DWORD manager, const float* at, DWORD player) { return ((bool (__fastcall*)(DWORD, void*, const float*, DWORD))ZONE_FN)(manager, nullptr, at, player); }
static bool __fastcall Anywhere(DWORD manager, void*, const float* at, DWORD player) { return Zone(manager, at, player) || (g_deploy && Phase() == 1 && at[0] > -4e6f && at[0] < 4e6f && at[1] > -4e6f && at[1] < 4e6f && OnMap(at[0], at[1])); }
static const float CROSS = 2;
static void Drive(const Net& n, const float* to, float* far_) { // Dijkstra. The same numbers in the same order on every computer
    static struct { float d; int k; } heap[131072]; int c = 0; auto push = [&](float d, int k) { if (c >= 131072) return; int i = c++; while (i && heap[(i - 1) / 2].d > d) { heap[i] = heap[(i - 1) / 2]; i = (i - 1) / 2; } heap[i].d = d; heap[i].k = k; };
    for (int k = n.first; k <= n.last; ++k) far_[k] = 1e18f; for (int k = n.first + 1; k < n.last; ++k) { const float dx = Node(n, k)[0] - to[0], dy = Node(n, k)[1] - to[1]; far_[k] = CROSS * Root(dx * dx + dy * dy); push(far_[k], k); }
    while (c) {
        const float d = heap[0].d; const int k = heap[0].k; const auto e = heap[--c]; int i = 0; for (int j; (j = 2 * i + 1) < c; i = j) { if (j + 1 < c && heap[j + 1].d < heap[j].d) ++j; if (heap[j].d >= e.d) break; heap[i] = heap[j]; } heap[i] = e; if (d > far_[k]) continue;
        const float* p = Node(n, k); const DWORD* w = (const DWORD*)p; for (DWORD l = w[3]; l < w[9] && l < w[3] + 16; ++l) { const int j = n.link[l]; if (j <= n.first || j >= n.last) continue; const float dx = Node(n, j)[0] - p[0], dy = Node(n, j)[1] - p[1], v = d + Root(dx * dx + dy * dy); if (v < far_[j]) { far_[j] = v; push(v, j); } }
    }
}
// Helicopters: the ground of the zone that is closest to where they shall go, a wood counts as 200 m closer, and never on a road.
static bool Perch(DWORD manager, DWORD player, const float* to, float* at) {
    const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4); const float WOOD_WORTH = 10400, OFF_ROAD = 1300, ROOM_ = 4200; float cx = 0, cy = 0, best = 1e18f; bool found = false;
    auto in = [&](float x, float y) { const float p[3] = {x, y, Ground(x, y)}; return OnMap(x, y) && Zone(manager, p, player); }; auto away = [&](float x, float y) { const float dx = x - to[0], dy = y - to[1]; return Root(dx * dx + dy * dy); };
    for (int i = 1; i < 160; ++i) for (int k = 1; k < 160; ++k) { const float x = m[0] + (m[2] - m[0]) * i / 160, y = m[1] + (m[3] - m[1]) * k / 160, d = away(x, y); if (d < best && in(x, y)) { best = d; cx = x; cy = y; found = true; } } if (!found) return false;
    static float road[4096][4]; int roads = 0; const float NEAR_ = 45000; Net n; if (Roads(n) && n.link) for (int k = n.first + 1; k < n.last; ++k) { const float* p = Node(n, k); const DWORD* w = (const DWORD*)p; for (DWORD i = w[3]; i < w[9] && i < w[3] + 16; ++i) { const int j = n.link[i]; if (j <= k || j >= n.last) continue; const float* q = Node(n, j);
        const float x0 = p[0] < q[0] ? p[0] : q[0], x1 = p[0] < q[0] ? q[0] : p[0], y0 = p[1] < q[1] ? p[1] : q[1], y1 = p[1] < q[1] ? q[1] : p[1]; if (x1 < cx - NEAR_ || x0 > cx + NEAR_ || y1 < cy - NEAR_ || y0 > cy + NEAR_ || roads >= 4096) continue; road[roads][0] = p[0]; road[roads][1] = p[1]; road[roads][2] = q[0]; road[roads++][3] = q[1]; } }
    auto clear = [&](float x, float y) { for (int i = 0; i < roads; ++i) { const float *r = road[i], dx = r[2] - r[0], dy = r[3] - r[1], l = dx * dx + dy * dy, t = l > 1 ? Clamp(((x - r[0]) * dx + (y - r[1]) * dy) / l, 0, 1) : 0, ex = x - r[0] - dx * t, ey = y - r[1] - dy * t; if (ex * ex + ey * ey < OFF_ROAD * OFF_ROAD) return false; }
        for (int i = 0; i < g_spots; ++i) { const float dx = g_spot[i][0] - x, dy = g_spot[i][1] - y; if (dx * dx + dy * dy < ROOM_ * ROOM_) return false; } return true; };
    best = 1e18f; found = false; const int R = (int)(40000 / 1000); for (int i = -R; i <= R; ++i) for (int k = -R; k <= R; ++k) { const float x = cx + i * 1000.0f, y = cy + k * 1000.0f; float d = away(x, y); if (d - WOOD_WORTH >= best || !in(x, y)) continue; if (Wooded(x, y)) d -= WOOD_WORTH; if (d >= best || !clear(x, y)) continue; best = d; at[0] = x; at[1] = y; found = true; }
    if (found) at[2] = Ground(at[0], at[1]); return found;
}
static bool Wait_(DWORD manager, DWORD player, const float* to, float* at, bool flies) { // the place in the zone
    // Taken is what the orders before this one were given: they come in the same order everywhere. The units that stand there are no measure: in the deployment a computer does not have those of the other players where they will be.
    auto taken = [&](float x, float y) { for (int i = 0; i < g_spots; ++i) { const float dx = g_spot[i][0] - x, dy = g_spot[i][1] - y; if (dx * dx + dy * dy < 4200.0f * 4200.0f) return true; } return false; };
    // The drive counts, not the straight line: along the roads as long as they are, across country twice that. All points of the road net get their distance to the goal, from there outwards.
    Net n; const bool roads = Roads(n) && !flies; static float far_[65536]; if (roads) Drive(n, to, far_);
    float best = 1e18f; bool found = false; auto look = [&](float x, float y, float cost) { if (cost >= best) return; const float p[3] = {x, y, Ground(x, y)}; if (!Zone(manager, p, player) || taken(x, y)) return; best = cost; found = true; memcpy(at, p, 12); };
    auto across = [&](float x, float y) { const float dx = x - to[0], dy = y - to[1]; return CROSS * Root(dx * dx + dy * dy); };
    if (roads) for (int k = n.first + 1; k < n.last; ++k) { const float* p = Node(n, k); look(p[0], p[1], far_[k]); if (n.link) { const DWORD* w = (const DWORD*)p; for (DWORD i = w[3]; i < w[9] && i < w[3] + 16; ++i) { const int j = n.link[i]; if (j <= k || j >= n.last) continue; const float *q = Node(n, j), dx = q[0] - p[0], dy = q[1] - p[1], l = Root(dx * dx + dy * dy); for (float s = 5000; s < l && s < 200000; s += 5000) { const float a = far_[k] + s, b = far_[j] + l - s; look(p[0] + dx * s / l, p[1] + dy * s / l, a < b ? a : b); } } } }
    if (flies) return Perch(manager, player, to, at);
    if (!found) { const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4); for (int i = 1; i < 96; ++i) for (int k = 1; k < 96; ++k) { const float x = m[0] + (m[2] - m[0]) * i / 96, y = m[1] + (m[3] - m[1]) * k / 96; look(x, y, across(x, y)); } }
    return found;
}
static void NewBattle(); static DWORD __fastcall Make(DWORD order, void* edx, DWORD a, DWORD i, DWORD c, DWORD* id) {
    NewBattle(); auto fn = (DWORD (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD, DWORD*))MAKE_FN; const DWORD kind = *(DWORD*)(order + 0xc), player = *(DWORD*)(order + 8), more = *(DWORD*)(order + 0x5c); float* at = i < 4 ? (float*)(order + 0x1c + 16 * i) : more ? (float*)(more + 16 * (i - 4)) : nullptr;
    if (!g_deploy || !at || *(int*)(order + 0x90) != 1 || Phase() != 1 || !kind || *(DWORD*)(kind + 0xa8) == 7) return fn(order, edx, a, i, c, id); // 7: planes wait beside the map
    const DWORD manager = PhaseManager(), world = *(DWORD*)WORLD; if (g_dest_world != world) { g_dests = g_spots = 0; g_dest_world = world; } auto spot = [](const float* p) { if (g_spots < 512) { g_spot[g_spots][0] = p[0]; g_spot[g_spots++][1] = p[1]; } };
    auto fresh = [&] { for (int k = 0; k < g_dests; ++k) if (g_dest[k].id == *id) g_dest[k].id = ~0u; }; // a unit that was taken back has given its number to this one
    if (Zone(manager, at, player)) { spot(at); const DWORD r = fn(order, edx, a, i, c, id); if (r && *id != ~0u) fresh(); return r; }
    if (!*(DWORD*)(kind + 0xf8)) { // UnitMovingType 0: a building, it cannot drive there. It stands at the place of the zone that is closest
        float home[3], sent[3]; memcpy(sent, at, 12); if (!Perch(manager, player, at, home)) return fn(order, edx, a, i, c, id); spot(home); memcpy(at, home, 12); const DWORD r = fn(order, edx, a, i, c, id); memcpy(at, sent, 12); if (r && *id != ~0u) fresh(); return r;
    }
    float to[3], from[3]; memcpy(to, at, 12); if (!Wait_(manager, player, to, from, *(DWORD*)(kind + 0xa8) == 11)) { static int said; if (++said <= 10) Log("deployment: no free place in the zone\r\n"); return fn(order, edx, a, i, c, id); }
    spot(from); memcpy(at, from, 12); const DWORD r = fn(order, edx, a, i, c, id); memcpy(at, to, 12); if (r && *id != ~0u) fresh(); // the order stays as it was sent
    if (r && *id != ~0u && g_dests < 256) { Dest& d = g_dest[g_dests]; d = {*id, player, NetName(*id), from[0], from[1], to[0], to[1], 0, *(DWORD*)(kind + 0xa8) == 11}; MemoryBarrier(); ++g_dests; } static int said; if (++said <= 60) Log("deployment: unit %08x, network %08x, waits at %d,%d for %d,%d\r\n", *id, NetName(*id), (int)from[0], (int)from[1], (int)to[0], (int)to[1]); return r;
}
static DWORD Driver(DWORD company) { // who has to get the order: infantry in a vehicle is driven, so it is the company of the vehicle (or of what carries that)
    for (int k = 0; k < 3; ++k) { const Units u = Of(company); const DWORD l = u.count ? In(All(LOADED), u.at[0]) : 0, on = l ? Place_(l) : ~0u, up = on != ~0u ? CompanyOf(on) : ~0u; if (up == ~0u) break; company = up; } return company;
}
static bool Waits(const Dest& d) { // still there, and nobody has moved it since
    if (d.id == ~0u || NetName(d.id) != d.name || !((DWORD (__fastcall*)(const DWORD*, void*))0xb006d0u)(&d.id, nullptr)) return false; const Units u = Of(Driver(d.id)); const DWORD m = u.count ? In(All(0xac), u.at[0]) : 0; if (!m) return false; const float x = *(float*)(m + 0x30) - d.sx, y = *(float*)(m + 0x34) - d.sy; return x * x + y * y < 6000.0f * 6000.0f;
}
// The player gives such a unit an order of his own: that one counts, it is not sent to the first place any more. units: numbers of companies, or of units
static void OwnOrder(const DWORD* units, DWORD count, const float* a) {
    if (!g_dests || !units || !count || count > 512 || g_dest_world != *(DWORD*)WORLD) return; for (int i = 0; i < g_dests; ++i) {
        Dest& d = g_dest[i]; if (d.id == ~0u || (Abs(a[0] - d.x) < 50 && Abs(a[1] - d.y) < 50) || !Waits(d)) continue; const DWORD driver = Driver(d.id); const Units u = Of(d.id), v = Of(driver); bool hit = false;
        for (DWORD k = 0; k < count && !hit; ++k) { hit = units[k] == d.id || units[k] == driver; for (DWORD j = 0; j < u.count && !hit; ++j) hit = units[k] == u.at[j]; for (DWORD j = 0; j < v.count && !hit; ++j) hit = units[k] == v.at[j]; }
        if (hit) { static int said; if (++said <= 60) Log("deployment: unit %08x has an order of its own, %d,%d\r\n", d.id, (int)a[0], (int)a[1]); d.id = ~0u; }
    }
}
static int g_drive_at; // the step in which the orders are given (again)
static void DeployStep(int now) { // in every step: the battle has begun, off they go. The same order as the game's own for a reinforcement that comes to a place (0xbd7eb0). Who still stands there three seconds later gets it again
    if (!g_dests) { g_drive_at = 0; return; } if (g_dest_world != *(DWORD*)WORLD) { g_dests = g_drive_at = 0; return; } if (Phase() != 2) { g_drive_at = 0; return; } if (!g_drive_at) g_drive_at = now + 2; if (now < g_drive_at) return; g_drive_at = now + 15;
    int went = 0, carried = 0, left = 0; const int n = g_dests; for (int i = 0; i < n; ++i) {
        Dest& d = g_dest[i]; if (d.tries > 5 || !Waits(d)) continue; DWORD who_ = Driver(d.id); if (PlaneCompany(who_)) continue; carried += who_ != d.id;
        alignas(8) BYTE how[0x40] = {}; ((void* (__fastcall*)(void*, void*))0xb38390u)(how, nullptr); how[1] = d.flies; how[2] = 1; *(DWORD*)(how + 0x10) = 4; DWORD none = 0; ((void (__cdecl*)(DWORD*))0xb6f190u)(&none); *(DWORD*)(how + 0x14) = none;
        struct { const DWORD* at; DWORD count; } who = {&who_, 1}, whom = {}; const float to[3] = {d.x, d.y, Ground(d.x, d.y)}; DWORD free_[2] = {0x7f800000, 0x7f800000};
        ((DWORD (__cdecl*)(const void*, const void*, const float*, const void*, void*, DWORD, DWORD, DWORD, DWORD))0xb31620u)(&who, &whom, to, free_, how, 3, 0, 0, 0); ++went; left += ++d.tries <= 5;
    }
    Log("deployment: step %d, %d of %d units get the order to drive, %d of them carry others\r\n", now, went, n, carried); if (!went || !left) g_dests = 0;
}
// Squads leave a town block that has fallen: the same order as above, given in the simulation of every computer, also to those of the computer player. The nearest free ground outside of all blocks.
// Who is still inside three seconds later gets it again.
static struct Leaver { DWORD unit; /* the squad: its company */ int block, at, tries; } g_out_[64]; static int g_outs;
static int BlockAt(float x, float y) { const DWORD w = *(DWORD*)0x201eca4u; const float at[2] = {x, y}; return w ? ((int (__fastcall*)(DWORD, void*, const float*))0xda4370u)(w, nullptr, at) : -1; }
static void SendOut(DWORD unit, int block, int now) { for (int i = 0; i < g_outs; ++i) if (g_out_[i].unit == unit) return; if (g_outs < 64) g_out_[g_outs++] = {unit, block, now + 1, 0}; }
static void OutStep(int now) {
    static DWORD world; if (world != *(DWORD*)WORLD) { world = *(DWORD*)WORLD; g_outs = 0; } for (int i = 0; i < g_outs; ++i) {
        Leaver& o = g_out_[i]; if (now < o.at) continue; const DWORD wd = *(DWORD*)0x201eca4u, list = wd ? ((DWORD (__fastcall*)(DWORD, void*, int))0xda5d30u)(wd, nullptr, o.block) : 0; bool in = false; if (list) for (DWORD k = 0; k < *(DWORD*)(list + 0xc) && k < 8; ++k) in = in || (*(DWORD**)(list + 8))[k] == o.unit;
        const Units us = in ? Of(o.unit) : Units{}; const DWORD m = us.count ? In(All(0xac), us.at[0]) : 0; DWORD who_ = m ? o.unit : ~0u; bool found = false; float to[3] = {}; const float x = m ? *(float*)(m + 0x30) : 0, y = m ? *(float*)(m + 0x34) : 0;
        static const float WAY16[16][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {0.7071f, 0.7071f}, {-0.7071f, 0.7071f}, {-0.7071f, -0.7071f}, {0.7071f, -0.7071f}, {0.9239f, 0.3827f}, {0.3827f, 0.9239f}, {-0.3827f, 0.9239f}, {-0.9239f, 0.3827f}, {-0.9239f, -0.3827f}, {-0.3827f, -0.9239f}, {0.3827f, -0.9239f}, {0.9239f, -0.3827f}};
        if (who_ != ~0u && o.tries < 5) for (float r = 2600; r < 60000 && !found; r += 1300) for (auto& w : WAY16) { const float px = x + w[0] * r, py = y + w[1] * r; if (OnMap(px, py) && BlockAt(px, py) < 0 && BlockAt(px + w[0] * 1500, py + w[1] * 1500) < 0) { to[0] = px + w[0] * 1500; to[1] = py + w[1] * 1500; found = OnMap(to[0], to[1]); if (found) break; } }
        if (!found) { static int said; if (++said <= 60) Log("destruct: squad %08x %s block %d after %d orders\r\n", o.unit, in ? "stays in" : "is out of", o.block, o.tries); g_out_[i--] = g_out_[--g_outs]; continue; }
        to[2] = Ground(to[0], to[1]); alignas(8) BYTE how[0x40] = {}; ((void* (__fastcall*)(void*, void*))0xb38390u)(how, nullptr); how[1] = o.tries & 1; how[2] = 1; *(DWORD*)(how + 0x10) = 4; DWORD none = 0; ((void (__cdecl*)(DWORD*))0xb6f190u)(&none); *(DWORD*)(how + 0x14) = none;
        struct { const DWORD* at; DWORD count; } who = {&who_, 1}, whom = {}; DWORD free_[2] = {0x7f800000, 0x7f800000}; ((DWORD (__cdecl*)(const void*, const void*, const float*, const void*, void*, DWORD, DWORD, DWORD, DWORD))0xb31620u)(&who, &whom, to, free_, how, 3, 0, 0, 0); ++o.tries; o.at = now + 25;
        static int said; if (++said <= 60) Log("destruct: squad %08x leaves block %d, from %d %d to %d %d\r\n", o.unit, o.block, (int)x, (int)y, (int)to[0], (int)to[1]);
    }
}
// Only for the log: a plane whose evacuation the game calls finished, and when it is back in the airport (state 5 of its company).
static struct Gone_ { DWORD unit; int from; } g_flown[32]; static int g_flowns;
static void Flown(DWORD unit, int now) { for (int i = 0; i < g_flowns; ++i) if (g_flown[i].unit == unit) return; if (g_flowns < 32) g_flown[g_flowns++] = {unit, now}; }
static void EvacStep(int now) {
    static DWORD world; if (world != *(DWORD*)WORLD) { world = *(DWORD*)WORLD; g_flowns = 0; } const Mods m = All(0xac);
    for (int i = 0; i < g_flowns; ++i) {
        const DWORD u = g_flown[i].unit, c = In(All(0x108), CompanyOf(u)), p = In(m, u); const int age = now - g_flown[i].from; const bool home = c && *(int*)(c + 0x24) == 5; if (!home && age % 300) continue;
        if (home) Log("evac: plane %08x is in the airport, %d steps after it left\r\n", u, age); else if (age) Log("evac: plane %08x is STILL on its mission after %d steps, state %d %d, at %d %d %d\r\n", u, age, c ? *(int*)(c + 0x24) : -1, c ? *(int*)(c + 0x28) : -1, p ? (int)*(float*)(p + 0x30) : 0, p ? (int)*(float*)(p + 0x34) : 0, p ? (int)*(float*)(p + 0x38) : 0);
        if (home || age >= 1500) g_flown[i--] = g_flown[--g_flowns];
    }
}
static int Lines_(float (*to)[4], int most) { int c = 0; const DWORD w = *(DWORD*)WORLD; if (!w || g_dest_world != w || Phase() != 1) return 0; const DWORD me = *(DWORD*)(w + 0x64); for (int i = 0; i < g_dests && c < most; ++i) { const Dest& d = g_dest[i]; if (d.player == me && Waits(d)) { to[c][0] = d.sx; to[c][1] = d.sy; to[c][2] = d.x; to[c++][3] = d.y; } } return c; }
// The game's search for a free place for a flying unit that starts on the ground (0xae2d20) goes outwards in a spiral until it finds one. Its step is half the width of the unit's model. When that width is
// not a number (or 0), or there is no free place at all, it never ends: the battle stood still for ever when a cargo plane was put down (29 Dec, step 16). The same search with a sound step and an end.
typedef bool (__cdecl *StandsFn)(const float* at, const float* dir, DWORD body, float wide, DWORD how); static const DWORD SPIRAL_FN = 0xae2d20u, SPIRAL_CALLS[4] = {0xae2d0bu, 0xae66e0u, 0xae67aau, 0xcf0430u};
static float* __fastcall Spiral(DWORD body, void*, float* out, const float* from, const float* dir, float wide, float step, DWORD how) {
    const StandsFn stands = (StandsFn)0xae4de0u; auto sound = [](float v) { return v > -1e8f && v < 1e8f; }; alignas(16) float at[4] = {from[0], from[1], 0, 0}; static int said;
    // What went wrong (29 Dec): the step is the width of the box of the model (0xceffaa), and that box is empty for our planes: 0. If the first place is taken, the next one is 0 / 0, not a number. Either no such place is ever
    // free (freeze), or the plane is put there, and its smoke with it (crash at steps 3343 and 4170). So the step below has a least size. The second caller (0xcf0430) can also bring a direction 0 / 0 (0xcdf65e): put right where it lies.
    const float* m = (const float*)(*(DWORD*)(*(DWORD*)WORLD + 0x28) + 4); const float mx = (m[0] + m[2]) / 2, my = (m[1] + m[3]) / 2; const bool lost = !sound(at[0]) || !sound(at[1]), blind = !sound(dir[0]) || !sound(dir[1]) || (Abs(dir[0]) < 0.01f && Abs(dir[1]) < 0.01f);
    if ((lost || blind) && ++said <= 20) Log("free place: asked at %x %x, direction %x %x: put right\r\n", *(DWORD*)from, *(DWORD*)(from + 1), *(DWORD*)dir, *(DWORD*)(dir + 1));
    if (lost) { at[0] = mx; at[1] = my; if (how == 0x1c) if (const DWORD q = In(All(0xac), *(DWORD*)(body - 8))) { const float* w = (const float*)(q + 0x30); if (sound(w[0]) && sound(w[1])) { at[0] = w[0]; at[1] = w[1]; } } } // 0x1c: a flying unit, its number stands before the body
    if (blind) { const float x = mx - at[0], y = my - at[1], l = Root(x * x + y * y); float* d = (float*)dir; d[0] = l > 1 ? x / l : 1; d[1] = l > 1 ? y / l : 0; }
    const float base[2] = {at[0], at[1]};
    // A small step is a right one (half the width of a tank is 250 to 330): only 0 and nonsense are changed.
    if (ArmoryPlace(at[0], at[1]) || stands(at, dir, body, wide, how)) { out[0] = at[0]; out[1] = at[1]; return out; } const float was = step; if (!(step >= 50 && step <= 20000)) step = 5000; if (!(wide >= 0 && wide <= 20000)) wide = 5000;
    float x = -dir[0] * step, y = -dir[1] * step; if (x * x + y * y < 1) x = -step, y = 0; int n = 0; bool found = false; for (; n < 6000 && x * x + y * y < 1e12f; ++n) { at[0] = base[0] + x; at[1] = base[1] + y; if (stands(at, dir, body, wide, how)) { found = true; break; } const float l = step / Root(x * x + y * y), a = -y * l, b = x * l; x += a; y += b; }
    if ((was != step || !found) && ++said <= 20) Log("free place: from %d,%d, step %x became %d, %s after %d tries\r\n", (int)base[0], (int)base[1], *(const DWORD*)&was, (int)step, found ? "found" : "NOT FOUND", n);
    out[0] = found ? at[0] : base[0]; out[1] = found ? at[1] : base[1]; return out;
}
static void Spirals() { BYTE b[5]; for (DWORD c : SPIRAL_CALLS) if (!Rd(c, b, 5) || b[0] != 0xe8 || c + 5 + *(DWORD*)(b + 1) != SPIRAL_FN) { Log("free place: off, unexpected game version\r\n"); return; } for (DWORD c : SPIRAL_CALLS) SwapCall(c, SPIRAL_FN, (void*)&Spiral); Log("free place: the search has an end\r\n"); }
static void Deployment() {
    Spirals();
    BYTE b[5]; for (DWORD c : ZONE_CALLS) if (!Rd(c, b, 5) || b[0] != 0xe8 || c + 5 + *(DWORD*)(b + 1) != ZONE_FN) { Log("deployment anywhere off: unexpected game version\r\n"); return; }
    if (!SwapCall(MAKE_CALL, MAKE_FN, (void*)&Make)) { Log("deployment anywhere off: unexpected game version\r\n"); return; } for (DWORD c : ZONE_CALLS) SwapCall(c, ZONE_FN, (void*)&Anywhere); g_deploy = true; Log("deployment anywhere on\r\n");
}
