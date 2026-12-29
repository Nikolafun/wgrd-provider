// The cargo hold (part of cargo.cpp): a plane carries several units, up to a number of slots. The game knows exactly one load for each transporter: a
// handle in the transporter (unit and company) and one in the load that points back. The handle in the load is enough to find all loads of a plane, so
// nothing else is remembered here. While the game's own code loads or unloads something, its single place is lent to that load and given back after it.
// All of it runs in the simulation step with the same values on every computer. Only Kinds() is read by the interface.
static const DWORD TRANSPORTER = 0x1f4, HOLDER = 0x1f0, LOADED = 0x1ec, COMPANY_OF = 0x148; // modules: transporter, its company, a unit that can be loaded, the company of a unit
struct Mods { DWORD* at; DWORD count; DWORD* idle; DWORD idles; };
static Mods All(DWORD kind) {
    Mods m = {}; struct { DWORD* at; DWORD count; } a = {}, b = {}; const DWORD kinds = *(DWORD*)0x201e6a0u, box = kinds ? *(DWORD*)(0x2026f10u + 4 * *(DWORD*)(kinds + kind)) : 0;
    if (box) ((void (__fastcall*)(DWORD, void*, void*, void*))*(DWORD*)(*(DWORD*)box + 0x3c))(box, nullptr, &a, &b); m.at = a.at; m.count = a.count; m.idle = b.at; m.idles = b.count; return m;
}
static DWORD In(const Mods& m, DWORD id) { const DWORD i = id & 0xffff; if (id == ~0u) return 0; DWORD r = m.at && i < m.count ? m.at[i] : 0; if (!r && m.idle && i < m.idles) r = m.idle[i]; return r; }
static DWORD UnitAt(DWORD id) { return id == ~0u ? 0 : ((DWORD (__fastcall*)(DWORD*, void*))0xb00690u)(&id, nullptr); }
static DWORD NetName(DWORD id) { const DWORD e = id == ~0u ? 0 : ((DWORD (__fastcall*)(DWORD*, void*))0xb006d0u)(&id, nullptr); return e ? *(DWORD*)(e + 0x1c) : 0; } // the number that orders carry. The unit numbers themselves differ from computer to computer: nothing in a battle may be put in order by them
static const int PLANE_KINDS = 40; static int g_slots, g_plane_room[PLANE_KINDS]; static DWORD PlaneKind(int i); static struct Heavy { DWORD kind; int slots; } g_heavy[2048]; static int g_heavies; static char* g_names; static volatile bool g_known; // g_names: the lines of cargo.txt, looked up when the first plane is asked about
static bool Plane_(DWORD id) { // one of our planes?
    if (id == ~0u) return false; const DWORD u = ((DWORD (__cdecl*)(DWORD*))UNIT_FN)(&id), d = u ? *(DWORD*)(u + 4) : 0; if (!d) return false; const float off = *(float*)(d + 0x18) - g_height; return off > -0.5f && off < 0.5f;
}
static DWORD g_jumper[128]; static int g_jumpers; static bool Falling(DWORD company); static void Rescue(DWORD id);
static CRITICAL_SECTION g_names_lock; // the interface and the simulation may both be the first to ask
static void Names() {
    char* at = g_names, *w[12]; int n, v; while ((n = NextLine(at, w, 12)) >= 0) if (n > 1 && !strcmp(w[0], "drop")) { for (int i = 1; i < n && g_jumpers < 128; ++i) { char path[128]; snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", w[i]); if (const DWORD o = FindObject(path)) g_jumper[g_jumpers++] = o; else Log("drop: no unit %s\r\n", w[i]); } } else if (n > 1 && Number(w[0], v)) for (int i = 1; i < n && i < 12 && g_heavies < 2048; ++i) { char path[128]; snprintf(path, sizeof path, "$/GFX/Everything/Descriptor_Unit_%s", w[i]); if (const DWORD o = FindObject(path)) g_heavy[g_heavies++] = {o, v}; }
    Log("hold: %d slots, %d kinds of units with their own number, %d that can jump\r\n", g_slots, g_heavies, g_jumpers);
}
static void Know() { if (!g_known && g_names) { EnterCriticalSection(&g_names_lock); if (!g_known) Names(); g_known = true; LeaveCriticalSection(&g_names_lock); } }
static int Bare(DWORD id) { // infantry 1, a vehicle that is not in the list 2
    const DWORD u = UnitAt(id), kind = u ? *(DWORD*)(u + 0xdc) : 0; if (!kind) return 2; if (((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1) return 1;
    Know();
    for (int i = 0; i < g_heavies; ++i) if (g_heavy[i].kind == kind) return g_heavy[i].slots; return 2;
}
static int Loads(DWORD plane, DWORD* to, int most) { // the units inside, by their number in the network
    const Mods m = All(LOADED); int n = 0; for (int part = 0; part < 2; ++part) { const DWORD* at = part ? m.idle : m.at; for (DWORD i = 0, c = part ? m.idles : m.count; at && i < c; ++i) if (at[i] && *(DWORD*)(at[i] + 0x10) == plane && n < most) { const DWORD id = *(DWORD*)(at[i] + 8); bool twice = false; for (int k = 0; k < n; ++k) twice |= to[k] == id; if (!twice) to[n++] = id; } }
    for (int i = 1; i < n; ++i) for (int k = i; k && NetName(to[k]) < NetName(to[k - 1]); --k) { const DWORD t = to[k]; to[k] = to[k - 1]; to[k - 1] = t; } return n;
}
static int Slots(DWORD id) { DWORD in[16]; int s = Bare(id); for (int i = 0, n = Loads(id, in, 16); i < n; ++i) s += Bare(in[i]); return s; } // a vehicle with infantry inside: both
static DWORD CompanyModule(DWORD id) { return In(All(COMPANY_OF), id); }
static DWORD CompanyOf(DWORD id) { const DWORD m = In(All(COMPANY_OF), id); return m ? *(DWORD*)(m + 0x10) : ~0u; }
struct Units { const DWORD* at; int count; };
static Units Of(DWORD company) { // the units of a company
    Units u = {}; if (company == ~0u) return u; const DWORD c = In(All(0x1f8), company); if (c) { u.at = *(const DWORD**)(c + 0x30); u.count = *(int*)(c + 0x34); if (!u.at || u.count < 0 || u.count > 16) u = {}; } return u;
}
static bool PlaneCompany(DWORD company) { const Units u = Of(company); return u.count && Plane_(u.at[0]); }
static int Bars(DWORD plane);
static int Used(DWORD plane, DWORD without) { DWORD l[32]; const int n = Loads(plane, l, 32); int s = Bars(plane); /* supplies */ for (int i = 0; i < n; ++i) if (CompanyOf(l[i]) != without) s += Slots(l[i]); return s; }
static int RoomOf(DWORD plane) { const DWORD u = UnitAt(plane), kind = u ? *(DWORD*)(u + 0xdc) : 0; for (int i = 0; kind && i < PLANE_KINDS; ++i) if (g_plane_room[i] && PlaneKind(i) == kind) return g_plane_room[i]; return g_slots; }
static bool Fits(DWORD load, DWORD holder) { // one unit for each plane, as in the game
    const Units a = Of(load), b = Of(holder); if (!a.count || !b.count || a.count > b.count) return false; for (int i = 0; i < a.count; ++i) if (Used(b.at[i], load) + Slots(a.at[i]) > RoomOf(b.at[i])) return false; return true;
}
static DWORD& Place_(DWORD module) { return *(DWORD*)(module + 0x10); } // the game's single place

// May this unit be loaded? Asked for the mouse pointer as well: nothing is changed here.
static const DWORD CAN_FN = 0xd88bc0u;
static bool __cdecl Can(DWORD* load, DWORD* holder, DWORD still) {
    const bool yes = ((bool (__cdecl*)(DWORD*, DWORD*, DWORD))CAN_FN)(load, holder, still); if (*load == ~0u || *holder == ~0u || *load == *holder || !PlaneCompany(*holder)) return yes;
    const DWORD h = In(All(HOLDER), *holder); if (!h || Place_(h) == *load) return yes; if (yes) return Fits(*load, *holder); if (Place_(h) == ~0u) return false;
    const Units a = Of(*load), b = Of(*holder); const DWORD t = b.count ? In(All(TRANSPORTER), b.at[0]) : 0, l = a.count ? In(All(LOADED), a.at[0]) : 0; if (!t || !l || Place_(l) != ~0u) return false;
    if (!((bool (__cdecl*)(DWORD, DWORD))0xd88f20u)(*(DWORD*)(t + 4), *(DWORD*)(l + 4)) || !Fits(*load, *holder)) return false; // same category?
    if (still & 0xff) { const Mods c = All(0x1f8); for (int i = 0; i < 2; ++i) { const DWORD o = In(c, i ? *load : *holder); if (!o || ((bool (__fastcall*)(DWORD, void*))0xda8d30u)(o, nullptr)) return false; } } return true;
}
// A unit is on its way into the plane: is there still room? Asked in every step.
static const DWORD READY_CALL = 0xd235d4u, READY_FN = 0xd8d080u;
static bool __cdecl Ready(DWORD* plane, DWORD* load) {
    auto fn = (bool (__cdecl*)(DWORD*, DWORD*))READY_FN; if (!Plane_(*plane)) return fn(plane, load);
    const DWORD c = CompanyOf(*plane), l = CompanyOf(*load), h = In(All(HOLDER), c), t = In(All(TRANSPORTER), *plane); if (!h || !t) return fn(plane, load);
    const DWORD was = Place_(h), one = Place_(t); if (was == ~0u && one == ~0u) return fn(plane, load); if (!Fits(l, c)) return false; // false: the order is given up
    Place_(h) = Place_(t) = ~0u; const bool r = fn(plane, load); Place_(h) = was; Place_(t) = one; return r;
}
// The loading order of both companies ends when no transporter is empty any more (0xd16ab0 for the load, 0xd16d30 for the transporter). For a plane the room counts.
static const DWORD VACANT_CALL[2] = {0xd16c6eu, 0xd16f12u}, VACANT_FN = 0xd8ade0u;
static bool __cdecl Room(DWORD module, DWORD frame, DWORD side) { // frame: of the game's function. side 0: its first value is the load; 1: it is the transporter, and the load is behind a local
    if (Place_(module) == ~0u) return true; const DWORD id = *(DWORD*)(module + 8); if (!Plane_(id)) return false;
    const DWORD load = *(DWORD*)*(DWORD*)(side ? frame - 0x10 : frame + 8), c = CompanyOf(id); const bool r = Fits(load, c); static int said; if (++said <= 60) Log("hold: company %08x wants in, %d of %d slots taken: %s\r\n", load, Used(id, load), RoomOf(id), r ? "yes" : "no room"); return r;
}
static bool RoomCall(int side) {
    BYTE* const c = (BYTE*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE), *p = c; if (!c) return false;
    *p++ = 0x6a; *p++ = (BYTE)side; *p++ = 0x55; *p++ = 0x51; *p++ = 0xe8; *(DWORD*)p = (DWORD)&Room - ((DWORD)p + 4); p += 4; *p++ = 0x83; *p++ = 0xc4; *p++ = 12; *p++ = 0xc3; // Room(ecx, ebp, side)
    return SwapCall(VACANT_CALL[side], VACANT_FN, c);
}
// Units that arrived are loaded, one company after the other. The game leaves one out if the transporter has something already; for a plane the room counts.
static const DWORD JOIN = 0xd90e1au, JOIN_YES = 0xd90e24u, JOIN_NO = 0xd91148u; // compare and jump, 10 bytes
static bool __cdecl Join(DWORD load, DWORD module) {
    if (Place_(module) == ~0u) return true; if (Place_(module) == load) return false; const Units mine = Of(load); if (const DWORD m = mine.count ? In(All(LOADED), mine.at[0]) : 0; m && Place_(m) != ~0u) return false; /* already inside */ const DWORD holder = *(DWORD*)(module + 8); if (!PlaneCompany(holder) || !Fits(load, holder)) return false;
    if (++g_said <= 3000) Log("hold: one more unit, %d of %d slots were taken\r\n", Used(Of(holder).at[0], load), RoomOf(Of(holder).at[0])); return true;
}
static bool JoinJump() {
    BYTE* const c = (BYTE*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE), *p = c; DWORD old; if (!c || !VirtualProtect((void*)JOIN, 10, PAGE_EXECUTE_READWRITE, &old)) return false;
    *p++ = 0x60; *p++ = 0x51; *p++ = 0x50; *p++ = 0xe8; *(DWORD*)p = (DWORD)&Join - ((DWORD)p + 4); p += 4; *p++ = 0x83; *p++ = 0xc4; *p++ = 8; *p++ = 0x84; *p++ = 0xc0; *p++ = 0x61; // pushad, Join(eax, ecx), test al, popad
    *p++ = 0x0f; *p++ = 0x84; *(DWORD*)p = JOIN_NO - ((DWORD)p + 4); p += 4; *p++ = 0xe9; *(DWORD*)p = JOIN_YES - ((DWORD)p + 4);
    *(BYTE*)JOIN = 0xe9; *(DWORD*)(JOIN + 1) = (DWORD)c - (JOIN + 5); VirtualProtect((void*)JOIN, 10, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)JOIN, 10); return true;
}
// The last step of loading. The game's units wait for a transporter that hovers down to a meeting point; a plane stands where it stands, so that point is never reached.
// A company with the order to get into one of our planes gets in as soon as it is next to it: the same message the game sends itself (0xd17900), so everything after it is the game's own code.
static const float DOOR = 9500, DOOR_FAR = 17000; // a C-17 is about 11000 long and 11000 wide
static struct Boarder { DWORD id; int seen, sent, still; float x, y; } g_board[64];
// The game gives such an order up when the company comes to a stop before it is inside (the meeting point is never free), and the player had to click again. The wish is kept: who stands without any other order near the plane it was sent to gets in.
static struct Wish_ { DWORD id, name, holder; int at; } g_wishes[64]; static const float DOOR_WISH = 30000; static DWORD g_wish_world;
static void Wished(DWORD id, DWORD holder, int now) { Wish_* w = nullptr; for (auto& q : g_wishes) if (q.name && q.id == id) w = &q; if (!w) for (auto& q : g_wishes) if (!w && (!q.name || now - q.at > 600)) w = &q; if (w) *w = {id, NetName(id), holder, now}; }
// Whose place or direction in the world is not a number? Told once for each of the first ones, with what it does
static void Numbers(const Mods& places, int now) {
    static int said; if (said >= 20) return; static DWORD last; for (DWORD i = 0; places.at && i < places.count; ++i) {
        const DWORD m = places.at[i]; if (!m) continue; static const int OF[9] = {0x30, 0x34, 0x38, 0x50, 0x54, 0x58, 0x70, 0x74, 0x78}; for (int k = 0; k < 9; ++k) { const float v = *(float*)(m + OF[k]); if (v > -1e9f && v < 1e9f) continue; const DWORD id = *(DWORD*)(m + 8); if (id == last) break; last = id; const DWORD c = CompanyOf(id), l = In(All(LOADED), id);
            ++said; Log("NOT A NUMBER: unit %08x, network %08x, value %x at %x, step %d, company %08x, inside %08x, plane %d\r\n", id, NetName(id), *(DWORD*)(m + OF[k]), OF[k], now, c, l ? Place_(l) : ~0u, (int)PlaneCompany(c)); break; }
    }
}
static void HoldStep(int now) {
    if (g_slots < 1) return; DWORD going = 0; ((void (__cdecl*)(DWORD*))0xb6f160u)(&going); const Mods orders = All(0xc8), places = All(0xac); Numbers(places, now);
    struct Way_ { DWORD name, m; }; static Way_ who_[256]; int all = 0; // two that want the last room: the order must be the same on every computer
    for (int part = 0; part < 2; ++part) { DWORD* const at = part ? orders.idle : orders.at; for (DWORD i = 0, c = part ? orders.idles : orders.count; at && i < c && all < 256; ++i) if (at[i] && *(DWORD*)(at[i] + 0x10) == going) who_[all++] = {NetName(*(DWORD*)(at[i] + 8)), at[i]}; }
    for (int i = 1; i < all; ++i) for (int k = i; k && who_[k].name < who_[k - 1].name; --k) { const Way_ t = who_[k]; who_[k] = who_[k - 1]; who_[k - 1] = t; }
    { for (int i = 0; i < all; ++i) {
        const DWORD m = who_[i].m; if (!m || *(DWORD*)(m + 0x10) != going || !*(DWORD*)(m + 0x18)) continue; const DWORD id = *(DWORD*)(m + 8), holder = *(DWORD*)(*(DWORD*)(m + 0x18) + 0x10); if (holder == ~0u || holder == id || !PlaneCompany(holder)) continue;
        Wished(id, holder, now);
        const Units u = Of(id); const DWORD plane = Of(holder).at[0], pm = In(places, plane), l = u.count ? In(All(LOADED), u.at[0]) : 0; if (!pm || !l || Place_(l) != ~0u) continue;
        const Plane* p = nullptr; for (const auto& q : P) if (q.o && q.unit == plane && now - q.seen < 20) p = &q; float far_ = 0, x = 0, y = 0; bool there = true;
        for (int k = 0; k < u.count; ++k) { const DWORD um = In(places, u.at[k]); if (!um) { there = false; break; } x = *(float*)(um + 0x30); y = *(float*)(um + 0x34); const float a = x - *(float*)(pm + 0x30), b = y - *(float*)(pm + 0x34), d = Root(a * a + b * b); if (d > far_) far_ = d; } if (!there) continue;
        Boarder* b = nullptr; for (auto& q : g_board) if (q.id == id && now - q.seen < 10) b = &q; if (!b) for (auto& q : g_board) if (!q.id || now - q.seen >= 10) { q = {}; q.id = id; q.sent = -1000; q.x = x; q.y = y; b = &q; break; } if (!b) continue;
        const int before = b->still; b->seen = now; if (Abs(b->x - x) + Abs(b->y - y) > 60) { b->still = 0; b->x = x; b->y = y; } else ++b->still; const bool down = p && p->mode == GROUND, room = Fits(id, holder);
        static int said; if (((now % 10 == 0 && b->still < 30) || (before == 14 && b->still == 15)) && ++said <= 300) Log("hold: company %08x is %d from the plane, stands for %d steps, plane %s, %s\r\n", id, (int)far_, b->still, down ? "ready" : "not ready", room ? "room" : "no room");
        if (!down || !room || now - b->sent < 15 || !(far_ < DOOR_FAR)) continue; b->sent = now; DWORD who = id; ((void (__cdecl*)(DWORD*))0xd17900u)(&who); if (++g_said <= 3000) Log("hold: company %08x gets in, %d away\r\n", id, (int)far_);
    } }
    // Those whose order is over
    if (g_wish_world != *(DWORD*)WORLD) { g_wish_world = *(DWORD*)WORLD; memset(g_wishes, 0, sizeof g_wishes); } DWORD none = 0; ((void (__cdecl*)(DWORD*))0xb6f190u)(&none); int order[64], c = 0;
    for (int i = 0; i < 64; ++i) if (g_wishes[i].name) { int k = c++; while (k && g_wishes[order[k - 1]].name > g_wishes[i].name) { order[k] = order[k - 1]; --k; } order[k] = i; } // the same order on every computer
    for (int i = 0; i < c; ++i) {
        Wish_& w = g_wishes[order[i]]; if (now == w.at) continue; if (now < w.at || now - w.at > 600 || NetName(w.id) != w.name || !PlaneCompany(w.holder)) { w.name = 0; continue; }
        const DWORD m = In(orders, w.id); const Units u = Of(w.id); if (!m || !u.count) { w.name = 0; continue; } const DWORD does = *(DWORD*)(m + 0x10); if (does == going) continue; if (does != none) { w.name = 0; continue; } // it has another order now
        const DWORD plane = Of(w.holder).at[0], pm = In(places, plane), l = In(All(LOADED), u.at[0]); if (!pm || !l || Place_(l) != ~0u) { w.name = 0; continue; } const Plane* p = nullptr; for (const auto& q : P) if (q.o && q.unit == plane && now - q.seen < 20) p = &q;
        float far_ = 0; bool there = true; for (int k = 0; k < u.count; ++k) { const DWORD um = In(places, u.at[k]); if (!um) { there = false; break; } const float a = *(float*)(um + 0x30) - *(float*)(pm + 0x30), b = *(float*)(um + 0x34) - *(float*)(pm + 0x34), d = Root(a * a + b * b); if (d > far_) far_ = d; }
        if (!there || far_ > DOOR_WISH) { w.name = 0; continue; } if (!p || p->mode != GROUND || !Fits(w.id, w.holder)) continue;
        DWORD who = w.id; w.name = 0; static int said; if (++said <= 100) Log("hold: company %08x stands %d from the plane without an order, gets in\r\n", who, (int)far_); ((void (__cdecl*)(DWORD*))0xd17900u)(&who);
    }
}
// The messages behind loading and unloading of single units and whole companies. A message is a list of named values.
static DWORD* Value(DWORD message, DWORD name) { DWORD* const at = *(DWORD**)(message + 0x7c); for (DWORD i = 0, n = *(DWORD*)(message + 0x80); at && i < n && i < 32; ++i) if (*(DWORD*)(at[i] + 4) == name) return (DWORD*)(at[i] + 8); return nullptr; }
typedef void (__cdecl *MessageFn)(DWORD message); static MessageFn g_link, g_free, g_empty; // the game's functions, without our jump
static void __cdecl Link(DWORD message) { // unit into transporter
    const DWORD* t = Value(message, 0x2040c7du); const DWORD m = t && Plane_(*t) ? In(All(TRANSPORTER), *t) : 0, was = m ? Place_(m) : ~0u; if (was == ~0u) return g_link(message);
    Place_(m) = ~0u; g_link(message); if (Place_(m) == ~0u) Place_(m) = was;
}
static void __cdecl Free(DWORD message) { // unit out of the transporter: it appears where the plane stands. Ours then goes to its own place on a circle around the plane.
    const DWORD* t = Value(message, 0x2040c7du), *l = Value(message, 0x2040c7cu); const DWORD plane = t ? *t : ~0u, load = l ? *l : ~0u, m = t && l && Plane_(plane) ? In(All(TRANSPORTER), plane) : 0, k = m ? In(All(LOADED), load) : 0; if (!m || !k || Place_(k) != plane) return g_free(message);
    const DWORD was = Place_(m); Place_(m) = load; g_free(message); const bool out = Place_(k) == ~0u; if (!out) { Place_(m) = was; return; }
    DWORD rest[32]; const int left = Loads(plane, rest, 32); Place_(m) = was != load ? was : left ? rest[0] : ~0u; const int way = (left % 8) * 2 + (left / 8 & 1); const DWORD from = In(All(0xac), plane), to = In(All(0xac), load); if (!from || !to) return; const float r = left < 8 ? 3300.0f : 5400.0f;
    float at[3] = {*(float*)(from + 0x30) + DIR[way][0] * r, *(float*)(from + 0x34) + DIR[way][1] * r, *(float*)(from + 0x38)}, free[3] = {at[0], at[1], at[2]}; if (!OnMap(at[0], at[1])) return; const DWORD can = ((DWORD (__cdecl*)(const DWORD*))0xb9c000u)(&load);
    ((void (__fastcall*)(DWORD, void*, float*, const float*, DWORD, DWORD, DWORD))0xaedb10u)(*(DWORD*)(*(DWORD*)WORLD + 0x28), nullptr, free, at, can, 0xff, 0); if (!(Abs(free[0] - at[0]) < 60000 && Abs(free[1] - at[1]) < 60000)) { static int said; if (++said <= 20) Log("hold: the free place for %08x is far or not a number (%x %x)\r\n", load, *(DWORD*)free, *(DWORD*)(free + 1)); free[0] = at[0]; free[1] = at[1]; } free[2] = Ground(free[0], free[1]); ((void (__fastcall*)(DWORD, void*, const float*))0xb543d0u)(to, nullptr, free);
    if (++g_said <= 3000) Log("hold: unit %08x leaves, %d left inside, place %d,%d\r\n", load, left, (int)(free[0] - at[0]), (int)(free[1] - at[1]));
}
static void __cdecl Empty(DWORD message) { // a company leaves its transporter: with a plane everything leaves
    DWORD* const h = Value(message, 0x2040488u), *l = Value(message, 0x2040489u); if (!h || !l || !PlaneCompany(*h)) return g_empty(message);
    const DWORD first = *l, holder = *h; DWORD other[32]; int n = 0; const Units u = Of(holder); for (int i = 0; i < u.count; ++i) { DWORD in[32]; const int c = Loads(u.at[i], in, 32); for (int k = 0; k < c && n < 32; ++k) { const DWORD q = CompanyOf(in[k]); bool twice = q == first || q == ~0u; for (int j = 0; j < n; ++j) twice |= other[j] == q; if (!twice) other[n++] = q; } }
    DWORD air = ~0u; int went = 0; for (int i = -1; i < n; ++i) { const DWORD q = i < 0 ? first : other[i], m = In(All(HOLDER), holder); if (!m) break; if (Falling(q)) { air = q; continue; } /* outside already, under its parachute */ Place_(m) = q; *l = q; g_empty(message); ++went; }
    *l = first; if (air != ~0u) if (const DWORD m = In(All(HOLDER), holder)) Place_(m) = air; if (went > 1 && ++g_said <= 3000) Log("hold: %d companies leave the plane\r\n", went);
}
// A plane is lost, or given away: what happens to it happens to all that is inside.
static const DWORD LOST_CALL = 0xbb8e8du, LOST_FN = 0xd90a90u;
static void __cdecl Lost(DWORD* id, DWORD how) {
    Rescue(*id); DWORD more[64]; int n = 0; const Mods lm = All(HOLDER);
    if (const DWORD m = In(All(TRANSPORTER), *id)) { const DWORD own = Place_(m); DWORD in[32]; const int c = Loads(*id, in, 32); for (int i = 0; i < c; ++i) if (in[i] != own) more[n++] = in[i]; } // only our planes ever have more than one
    else if (const DWORD h = In(lm, *id)) { const DWORD own = Place_(h); const Units u = Of(*id); for (int i = 0; i < u.count; ++i) { DWORD in[32]; const int c = Loads(u.at[i], in, 32); for (int k = 0; own != ~0u && k < c && n < 64; ++k) { const DWORD q = CompanyOf(in[k]); bool twice = q == own || q == ~0u; for (int j = 0; j < n; ++j) twice |= more[j] == q; if (!twice) more[n++] = q; } } }
    ((void (__cdecl*)(DWORD*, DWORD))LOST_FN)(id, how); for (int i = 0; i < n; ++i) ((void (__cdecl*)(DWORD*, DWORD, DWORD))0xb7f870u)(&more[i], *(DWORD*)(how + 0xc), 0); if (n && ++g_said <= 3000) Log("hold: %d more inside a lost plane\r\n", n);
}
static MessageFn Jump(DWORD at, void* to, const BYTE (&first)[5]) { // the first five bytes are whole instructions
    BYTE b[5]; DWORD old; if (!Rd(at, b, 5) || memcmp(b, first, 5)) return nullptr; BYTE* const c = (BYTE*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!c || !VirtualProtect((void*)at, 5, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    memcpy(c, b, 5); c[5] = 0xe9; *(DWORD*)(c + 6) = at + 5 - ((DWORD)c + 10); *(BYTE*)at = 0xe9; *(DWORD*)(at + 1) = (DWORD)to - (at + 5); VirtualProtect((void*)at, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)at, 5); return (MessageFn)c;
}
static bool Hold() {
    static const DWORD CAN[3] = {0xc975e4u, 0xc98133u, 0xc98167u}; static const BYTE J[10] = {0x83, 0x79, 0x10, 0xff, 0x0f, 0x85, 0x24, 0x03, 0, 0}, A[5] = {0x55, 0x8b, 0xec, 0x6a, 0xff}, B[5] = {0x55, 0x8d, 0x6c, 0x24, 0x98}; BYTE b[10]; if (g_slots < 1) return false; InitializeCriticalSection(&g_names_lock);
    for (auto& c : (const DWORD[7][2]){{CAN[0], CAN_FN}, {CAN[1], CAN_FN}, {CAN[2], CAN_FN}, {READY_CALL, READY_FN}, {VACANT_CALL[0], VACANT_FN}, {VACANT_CALL[1], VACANT_FN}, {LOST_CALL, LOST_FN}}) if (!Rd(c[0], b, 5) || b[0] != 0xe8 || *(DWORD*)(b + 1) != c[1] - (c[0] + 5)) { Log("hold off: unexpected game version\r\n"); return false; }
    if (!Rd(JOIN, b, 10) || memcmp(b, J, 10) || !Rd(0xd8c290u, b, 5) || memcmp(b, A, 5) || !Rd(0xd8c480u, b, 5) || memcmp(b, A, 5) || !Rd(0xd8c770u, b, 5) || memcmp(b, B, 5)) { Log("hold off: unexpected game version\r\n"); return false; }
    if (!(g_link = Jump(0xd8c290u, (void*)&Link, A)) || !(g_free = Jump(0xd8c480u, (void*)&Free, A)) || !(g_empty = Jump(0xd8c770u, (void*)&Empty, B))) return false;
    bool r = SwapCall(READY_CALL, READY_FN, (void*)&Ready) && RoomCall(0) && RoomCall(1) && JoinJump() && SwapCall(LOST_CALL, LOST_FN, (void*)&Lost); for (DWORD c : CAN) r = SwapCall(c, CAN_FN, (void*)&Can) && r; Log("hold %s: %d slots\r\n", r ? "on" : "incomplete", g_slots); return r;
}
// For the inventory next to the name label: everything inside. to: 0 infantry, 1 vehicle, 2 tank, 3 supplies; size: slots. Returns -1 for a unit that is no such plane.
static int Kinds(DWORD plane, BYTE* to, BYTE* size, int most) {
    if (g_slots < 1 || !Plane_(plane) || !In(All(TRANSPORTER), plane)) return -1; /* a plane that carries supplies of its own shows them in its name plate, like a truck */ DWORD in[32]; const int c = Loads(plane, in, 32); int n = 0;
    auto add = [&](DWORD id) { if (n >= most) return; const int s = Bare(id); const DWORD u = UnitAt(id); size[n] = (BYTE)s; to[n++] = u && ((int (__fastcall*)(DWORD, void*))0xa72d10u)(u, nullptr) == 1 ? 0 : s >= 3 ? 2 : 1; };
    for (int i = 0; i < c; ++i) { if (Falling(CompanyOf(in[i]))) continue; add(in[i]); DWORD l[8]; for (int k = 0, m = Loads(in[i], l, 8); k < m; ++k) add(l[k]); } // a vehicle, then who sits in it
    if (const int bars = Bars(plane); bars && n < most) { size[n] = (BYTE)bars; to[n++] = 3; } // supplies, 1000 in each slot
    return n;
}
