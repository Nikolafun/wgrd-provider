// The airbase of the cargo planes (part of cargo.cpp): a building like the FOB. A plane can only be bought while its player has one, and it starts there: a new plane stands on its runway
// (runway.h) instead of coming from the edge of the map. cargo.txt names the planes and the bases; without such a base in the mod nothing changes.
static char g_base_names[4][64], g_plane_names[PLANE_KINDS][64]; static int g_bases, g_plane_kinds; static DWORD g_base[4], g_kind[PLANE_KINDS]; static DWORD g_base_world;
static char g_fob_names[8][64]; static int g_fob_kinds; // planes that are a supply base: they share the limit of cards with the usual one, see Counts in loadouts.cpp
static char g_missile_names[64][64]; static BYTE g_missile_how[64]; static int g_missiles; // kinds of missiles for the card: 1 ballistic, 2 stealth
static char g_drone_names[8][64]; static int g_drones; // small planes: only weapons with a range against helicopters may shoot at them, see Right in command.cpp
static bool DroneKind(DWORD kind) { static DWORD at[8], world; if (!g_drones || !kind) return false; if (world != *(DWORD*)WORLD) { char path[128]; for (int j = 0; j < g_drones; ++j) { snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", g_drone_names[j]); at[j] = FindObject(path); } world = *(DWORD*)WORLD; } for (int j = 0; j < g_drones; ++j) if (at[j] == kind) return true; return false; }
static DWORD PlaneKind(int i) { char path[128]; static DWORD at[PLANE_KINDS], world; if (world != *(DWORD*)WORLD) { DWORD k[PLANE_KINDS] = {}; for (int j = 0; j < g_plane_kinds; ++j) { snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", g_plane_names[j]); k[j] = FindObject(path); } memcpy(at, k, sizeof at); world = *(DWORD*)WORLD; } return at[i]; } // in the order of cargo.txt
static DWORD Owner(DWORD unit) { return ((DWORD (__fastcall*)(DWORD, void*))0xb00700u)(unit + 0x24, nullptr); }
static bool Bases() { // looked up once for every battle. The interface may ask at the same time: all is worked out first, then shown
    const DWORD world = *(DWORD*)WORLD; if (g_base_world != world || !world) {
        DWORD base[4] = {}, kind[PLANE_KINDS] = {}; int n = 0, m = 0; char path[128]; auto find = [&](const char* name) { snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", name); return FindObject(path); };
        for (int i = 0; i < g_bases; ++i) if (const DWORD o = find(g_base_names[i])) base[n++] = o; for (int i = 0; i < g_plane_kinds; ++i) if (const DWORD o = find(g_plane_names[i])) kind[m++] = o;
        memcpy(g_base, base, sizeof base); memcpy(g_kind, kind, sizeof kind); g_base_world = world; Log("airbase: %d kinds of bases, %d kinds of planes\r\n", n, m);
    }
    return g_base[0] != 0;
}
static bool Belongs(DWORD unit, DWORD player) { return Owner(unit) == player || *(DWORD*)(unit + 0x24) == *(DWORD*)(player + 0x20); } // by object or by number
static int Standing(Runway* to) { // all bases that stand. The interface asks too, so it gets a list of its own
    int n = 0; if (!Bases()) return 0; const Mods places = All(0xac), health = All(0x38);
    for (DWORD i = 0; places.at && i < places.count && n < 16; ++i) {
        const DWORD m = places.at[i], id = m ? *(DWORD*)(m + 8) : ~0u, u = m ? UnitAt(id) : 0; if (!u || NetName(id) < 0xc0000000u) continue; /* one that is only shown while it is placed is no base */ bool is = false; for (int k = 0; k < g_bases; ++k) is |= g_base[k] && *(DWORD*)(u + 0xdc) == g_base[k]; if (!is) continue;
        const DWORD h = In(health, id); if (h && *(float*)(h + 0x194) > 0 && *(float*)(h + 0x194) <= *(float*)(h + 0x19c)) continue;
        const float* f = (const float*)m; Runway& r = to[n++]; r.unit = id; r.x = f[12]; r.y = f[13]; r.z = f[14]; r.dx = f[28]; r.dy = f[29]; const float l = Root(r.dx * r.dx + r.dy * r.dy); if (l > 0.01f && l < 1e6f) { r.dx /= l; r.dy /= l; } else { r.dx = 1; r.dy = 0; } // place, direction
        static DWORD said[32]; static int told; bool known = told >= 32; for (int k = 0; k < told; ++k) known |= said[k] == id; if (!known) { said[told++] = id; Log("airbase: unit %08x at %d,%d height %d, direction %d,%d\r\n", id, (int)r.x, (int)r.y, (int)r.z, (int)(r.dx * 1000), (int)(r.dy * 1000)); }
    }
    for (int i = 1; i < n; ++i) for (int k = i; k && NetName(to[k].unit) < NetName(to[k - 1].unit); --k) { const Runway t = to[k]; to[k] = to[k - 1]; to[k - 1] = t; } return n; // the game's list has another order on every computer
}
static void Runways() { g_runways = Standing(g_runway); } // in every step of a plane
static int Team(DWORD player) { return player ? ((int (__fastcall*)(DWORD, void*))0xb79a10u)(player, nullptr) : -1; }
static bool Shared(DWORD unit, DWORD player) { return Belongs(unit, player) || Team(Owner(unit)) == Team(player); } // the bases of a team are there for all of its players
static int BaseOf(DWORD player, const Runway* r, int n) { for (int own = 1; own >= 0; --own) for (int i = 0; player && i < n; ++i) { const DWORD u = UnitAt(r[i].unit); if (u && (own ? Belongs(u, player) : Shared(u, player))) return i; } return -1; } // his own first, then one of his team, by unit number
static int MyRunway(DWORD o, float x, float y) {
    const DWORD u = g_runways ? UnitAt(*(DWORD*)(o + 8)) : 0; if (!u) return -1; int best = -1; float close = 1e18f; const DWORD mine = Owner(u);
    for (int i = 0; i < g_runways; ++i) { float a, s; Along(g_runway[i], x, y, a, s); const float e = a * a + s * s; const DWORD b = UnitAt(g_runway[i].unit); if (Abs(a) < 50000 && Abs(s) < 40000 && e < close && b && mine && Shared(b, mine)) { best = i; close = e; } } return best;
}
static const DWORD VALID_SLOT = 0x19aea80u + 9 * 4, VALID_FN = 0xc0cfb0u; // "can this order for a new unit be carried out?", asked on every computer
static bool __fastcall Valid(DWORD order, void* edx) {
    if (!((bool (__fastcall*)(DWORD, void*))VALID_FN)(order, edx)) return false; if (!Bases()) return true; bool plane = false; for (int i = 0; i < 3; ++i) for (int k = 0; k < g_plane_kinds; ++k) plane |= g_kind[k] && *(DWORD*)(order + 0xc + 4 * i) == g_kind[k]; // the unit, what brings it, what brings that
    if (!plane) return true; Runway r[16]; if (BaseOf(*(DWORD*)(order + 8), r, Standing(r)) >= 0) return true; static int said; if (++said <= 40) Log("airbase: no plane without a base (player %08x)\r\n", *(DWORD*)(order + 8)); return false;
}
static void AtBase(Plane& p, DWORD o) { // a new plane: on the start of the runway, then beside it, then somewhere around it
    const DWORD u = Bases() ? UnitAt(*(DWORD*)(o + 8)) : 0; const int k = u ? BaseOf(Owner(u), g_runway, g_runways) : -1; if (k < 0) return; const Runway r = g_runway[k];
    static const float PARK[7][2] = {{-17000, 0}, {-9000, 15500}, {-9000, -15500}, {10000, 15500}, {10000, -15500}, {29000, 15500}, {29000, -15500}};
    for (int i = 0; i < 55; ++i) {
        const int c = (i - 7) % 16; const float far_ = 44000 + 14000.0f * ((i - 7) / 16), a = i < 7 ? PARK[i][0] : DIR[c][0] * far_, s = i < 7 ? PARK[i][1] : DIR[c][1] * far_, x = r.x + a * r.dx - s * r.dy, y = r.y + a * r.dy + s * r.dx; if (!OnMap(x, y) || (i && !FreeGround(o, x, y))) continue;
        bool taken = false; for (const auto& q : P) if (Here(q) && Real(q) && &q != &p) { const Plane::Before b = Was(q); if (b.fresh || (b.mode != GROUND && b.mode != ROLL)) continue; const float ex = b.x - x, ey = b.y - y; if (ex * ex + ey * ey < 14000.0f * 14000.0f) taken = true; } if (taken) continue;
        const float way = i ? -1.0f : 1.0f; p.hx = way * r.dx; p.hy = way * r.dy; p.mode = GROUND; p.speed = p.pitch = p.bank = 0; p.hold = 25; Write(o, p, x, y, Floor(x, y) + At(o, 0x1c4)); Say(p, o, "starts at the airbase"); return;
    }
}

// The planes come with the base: a deck with a base has two planes for each card of it, without a card of their own and without activation points. When a battle begins every computer turns the
// decks of all players into lists "how many of this unit can be bought" (0xbbdc60). The game's own function adds ours to that list, so buying, prices and the menu work as for every other unit.
// The first plane of cargo.txt belongs to the first base, the second to the second.
static const DWORD STOCK_FN = 0xbbdc60u, STOCK_CALLS[] = {0xbb315eu, 0x10564a4u}; static const int PLANES_PER_CARD = 2;
static DWORD __fastcall Stock(DWORD to, void* edx, DWORD deck) {
    const DWORD r = ((DWORD (__fastcall*)(DWORD, void*, DWORD))STOCK_FN)(to, edx, deck); const DWORD* card = *(const DWORD**)(deck + 0x28); const DWORD n = *(DWORD*)(deck + 0x2c); if (!card || n > 200) return r;
    for (int k = 0; k < g_bases && k < g_plane_kinds; ++k) {
        char path[128]; snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", g_base_names[k]); const DWORD base = FindObject(path); snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", g_plane_names[k]); const DWORD plane = FindObject(path); if (!base || !plane) continue;
        int cards = 0; for (DWORD i = 0; i < n; ++i) cards += card[4 * i] == base; if (!cards) continue; const DWORD entry[4] = {plane, 0, 0, 0};
        ((DWORD (__fastcall*)(DWORD, void*, const DWORD*, int))0xbc40f0u)(to, nullptr, entry, PLANES_PER_CARD * cards); static int said; if (++said <= 20) Log("airbase: %d planes come with %d base card(s)\r\n", PLANES_PER_CARD * cards, cards);
    }
    return r;
}
static void Stocks() { int n = 0; for (DWORD c : STOCK_CALLS) n += SwapCall(c, STOCK_FN, (void*)&Stock); Log("airbase: planes come with it, %d of %d places\r\n", n, (int)(sizeof STOCK_CALLS / 4)); }
