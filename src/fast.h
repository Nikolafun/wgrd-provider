// Part of command.cpp: fast mode for old howitzers. With Caps Lock on, the orders of the player say so (bit in the mark that group speed uses, slot PACE), and every computer
// gives the howitzers in that order a hasty aim: a third of the time (10 seconds at least), but the shells land 1.3 times as far apart. The next order without it brings the normal aim back.
// Aim and spread are always read through the weapon: entry -> TMountedWeaponDescriptor (+0x14) -> TAmmunition (+0xc). A howitzer in fast mode points to a copy of the two; the mod's data stays as it is.
static const float FAST_LEAST = 10, FAST_SPREAD = 1.3f, OLD_AIM = 20; struct Hasty { DWORD real, copy; }; static Hasty Q_[512];
static bool Tube(DWORD d) { const DWORD m = d ? *(DWORD*)(d + 0xc) : 0; return m && *(DWORD*)(m + 0xec) == 1 && *(BYTE*)(m + 0xf1) && *(float*)(m + 0x54) == 200.0f && *(float*)(m + 0x58) >= OLD_AIM; } // a shell in an arc from a gun, not a rocket or a mortar, and slow to aim
static DWORD HastyOf(DWORD d) { // the copy for this weapon, made once
    for (auto& q : Q_) { if (q.real == d) return q.copy; if (q.real) continue;
        const DWORD at = (DWORD)VirtualAlloc(nullptr, 0x400, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!at) return 0; const DWORD m = *(DWORD*)(d + 0xc), m2 = at + 0x100; if (!Rd(d, (void*)at, 0x60) || !Rd(m, (void*)m2, 0x140)) return 0;
        *(DWORD*)(at + 4) = *(DWORD*)(m2 + 4) = 0x20000001; /* its count of users never reaches zero */ *(DWORD*)(at + 0xc) = m2; const float aim = *(float*)(m + 0x58) / 3; *(float*)(m2 + 0x58) = aim > FAST_LEAST ? aim : FAST_LEAST; *(float*)(m2 + 0x9c) *= FAST_SPREAD; *(float*)(m2 + 0xa0) *= FAST_SPREAD;
        q.copy = at; q.real = d; return at; }
    return 0;
}
// Guided shells (Krasnopol, Copperhead): a howitzer may carry them as a second weapon beside its normal shells, with their own stock. The mod's data gives such a shell no spread (0 to 1.5 units); that is how they
// are known here. With Caps Lock on, an order takes the guided shells, without it the normal ones. The weapon that has to wait points to a copy of its data with a range of zero, so the game does not use it.
static Hasty OFF_[256]; static struct { DWORD plain, guided; } g_pair[32]; static int g_pairs; // their ammunition
static DWORD RealOf(DWORD d) { for (const auto& q : OFF_) if (!q.real) break; else if (q.copy == d) return q.real; for (const auto& q : Q_) if (!q.real) break; else if (q.copy == d) return q.real; return d; }
static int ShellOf(DWORD d) { const DWORD m = d ? *(DWORD*)(d + 0xc) : 0; if (!m || !*(BYTE*)(m + 0xf1) || *(float*)(m + 0x54) != 200.0f || *(DWORD*)(m + 0x10c) || *(DWORD*)(m + 0x100)) return 0; const float a = *(float*)(m + 0x9c), b = *(float*)(m + 0xa0); return a > 0 && a <= 1.5f && b > 0 && b <= 1.5f ? 2 : 1; } // 0 something else (smoke, a rocket), 1 a shell in an arc, 2 a guided one
static DWORD OffOf(DWORD d) {
    for (auto& q : OFF_) { if (q.real == d) return q.copy; if (q.real) continue;
        const DWORD at = (DWORD)VirtualAlloc(nullptr, 0x400, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!at) return 0; const DWORD m = *(DWORD*)(d + 0xc), m2 = at + 0x100; if (!Rd(d, (void*)at, 0x60) || !Rd(m, (void*)m2, 0x140)) return 0;
        *(DWORD*)(at + 4) = *(DWORD*)(m2 + 4) = 0x20000001; *(DWORD*)(at + 0xc) = m2; memset((void*)(m2 + 0x6c), 0, 0x94 - 0x6c); q.copy = at; q.real = d; return at; }
    return 0;
}
struct Shells { DWORD at[2]; int left; bool set; }; // the two weapons, guided shells left, one of them waits already
static bool ShellsOf(DWORD m, Shells& o) {
    o = {}; if (!m || *(DWORD*)m != 0x19bf3a8u) return false; const DWORD* t = *(const DWORD**)(m + 0x20);
    for (DWORD i = 0, c = *(DWORD*)(m + 0x24); t && i < c && i < 16; ++i) for (DWORD k = 0, at = *(DWORD*)(t[i] + 0x20), e = *(DWORD*)(t[i] + 0x24); at && k < e && k < 16; ++k, at += 0x70) { const DWORD d = *(DWORD*)(at + 0x14), real = RealOf(d); const int w = ShellOf(real); if (!w || o.at[w - 1]) continue; o.at[w - 1] = at; for (const auto& q : OFF_) if (!q.real) break; else if (q.copy == d) o.set = true; }
    if (!o.at[0] || !o.at[1]) return false; const Stock* s = (const Stock*)*(DWORD*)(o.at[1] + 0x6c); o.left = s && s->part ? (int)((s->rest + s->going + s->magazine) / s->part) : 0; return true;
}
static void Choose(const Shells& o, bool guided) {
    if (guided && !o.left) guided = false; const DWORD a = RealOf(*(DWORD*)(o.at[0] + 0x14)), b = RealOf(*(DWORD*)(o.at[1] + 0x14)), off = OffOf(guided ? a : b); if (!off) return;
    *(DWORD*)(o.at[0] + 0x14) = guided ? off : a; *(DWORD*)(o.at[1] + 0x14) = guided ? b : off; const DWORD x = *(DWORD*)(a + 0xc), y = *(DWORD*)(b + 0xc); for (int i = 0; i < g_pairs; ++i) if (g_pair[i].plain == x) return; if (g_pairs < 32) g_pair[g_pairs++] = {x, y};
}
static void Guided(int now) { // on every computer the same: a howitzer that just came starts with its normal shells
    if (now % 5) return; const Arr w = Active(0x208); Shells o; for (DWORD i = 0; i < w.count; ++i) if (ShellsOf(w.at[i], o) && !o.set) { Choose(o, false); static int said; if (++said <= 20) Log("howitzers: one with %d guided shells\r\n", o.left); }
}
// The ring at the mouse while a howitzer looks for a place is the game's own spread at that distance. It is worked out with the ammunition the gun has now; the order that comes next may be fast or not.
static const DWORD SPREAD_CALL = 0xbdf76cu, SPREAD_FN = 0xc9bc60u; static float g_spread[2]; static volatile DWORD g_spread_at; // of the next order, of a normal one
static float __cdecl Spread(DWORD ammo, DWORD gun, DWORD place) {
    if (ammo && g_pairs) { DWORD real = ammo; for (const auto& q : OFF_) if (!q.real) break; else if (q.copy + 0x100 == ammo) real = *(DWORD*)(q.real + 0xc);
        for (int i = 0; i < g_pairs; ++i) if (g_pair[i].plain == real || g_pair[i].guided == real) { float both[2]; both[0] = ((float (__cdecl*)(DWORD, DWORD, DWORD))SPREAD_FN)(g_pair[i].guided, gun, place); both[1] = ((float (__cdecl*)(DWORD, DWORD, DWORD))SPREAD_FN)(g_pair[i].plain, gun, place); g_spread[0] = both[0]; g_spread[1] = both[1]; g_spread_at = GetTickCount(); return both[HastyOn() ? 0 : 1]; } }
    float r = ((float (__cdecl*)(DWORD, DWORD, DWORD))SPREAD_FN)(ammo, gun, place); if (!ammo || *(DWORD*)(ammo + 0xec) != 1) return r; bool hasty = false, tube = false; for (const auto& q : Q_) if (!q.real) break; else if (q.copy + 0x100 == ammo) hasty = tube = true;
    if (!tube) tube = *(BYTE*)(ammo + 0xf1) && *(float*)(ammo + 0x54) == 200.0f && *(float*)(ammo + 0x58) >= OLD_AIM; if (!tube) return r;
    const float normal = hasty ? r / FAST_SPREAD : r; r = HastyOn() ? normal * FAST_SPREAD : normal; g_spread[0] = r; g_spread[1] = normal; g_spread_at = GetTickCount(); return r;
}
static void RangesOf(DWORD id, OwnUnit& o) { // of all its weapons, without doubles, the longest first
    o.ranges = 0; const DWORD m = Both(0x208, id); if (!m || *(DWORD*)m != 0x19bf3a8u) return; const DWORD* t = *(const DWORD**)(m + 0x20);
    for (DWORD i = 0, c = *(DWORD*)(m + 0x24); t && i < c && i < 16; ++i) for (DWORD k = 0, at = *(DWORD*)(t[i] + 0x20), e = *(DWORD*)(t[i] + 0x24); at && k < e && k < 16; ++k, at += 0x70) {
        const DWORD d = RealOf(*(DWORD*)(at + 0x14)), a = d ? *(DWORD*)(d + 0xc) : 0; if (!a) continue; const float ground = *(float*)(a + 0x6c), low = *(float*)(a + 0x74), high = *(float*)(a + 0x7c), r = ground > 0 ? ground : low > 0 ? low : high; const BYTE air = ground > 0 ? 0 : low > 0 ? 1 : 2; if (!(r > 0)) continue;
        bool known = false; for (int j = 0; j < o.ranges; ++j) if (o.air[j] == air && r > o.range[j] * 0.98f && r < o.range[j] * 1.02f) { known = true; if (!o.shell[j][1] && *(long long*)(o.shell[j][0] + 0x30) != *(long long*)(a + 0x30)) o.shell[j][1] = a; } if (known || o.ranges == 6) continue;
        int j = o.ranges++; for (; j && o.range[j - 1] < r; --j) { o.range[j] = o.range[j - 1]; o.air[j] = o.air[j - 1]; o.shell[j][0] = o.shell[j - 1][0]; o.shell[j][1] = o.shell[j - 1][1]; } o.range[j] = r; o.air[j] = air; o.shell[j][0] = a; o.shell[j][1] = 0; }
}
static int Haste(DWORD id, bool on) { // the weapons of one unit
    const DWORD m = Both(0x208, id); if (!m || *(DWORD*)m != 0x19bf3a8u) return 0; Shells o; if (ShellsOf(m, o)) { Choose(o, on); return 1; } const DWORD* t = *(const DWORD**)(m + 0x20); int n = 0;
    for (DWORD i = 0, c = *(DWORD*)(m + 0x24); t && i < c && i < 16; ++i) for (DWORD k = 0, at = *(DWORD*)(t[i] + 0x20), e = *(DWORD*)(t[i] + 0x24); at && k < e && k < 16; ++k, at += 0x70) {
        DWORD& d = *(DWORD*)(at + 0x14); if (!on) { for (const auto& q : Q_) if (!q.real) break; else if (q.copy == d) { d = q.real; ++n; break; } } else if (Tube(d)) if (const DWORD c2 = HastyOf(d)) { d = c2; ++n; }
    }
    return n;
}
static void Hastes(const List* units, bool on) { // every order for a place comes by here
    if (!units || !units->at || !units->count) return; int n = 0; /* no short cut for "nobody has used this yet": it could be true on one computer and false on another */ const Arr a = Active(PLACE);
    for (DWORD i = 0; i < a.count; ++i) { const DWORD id = a.at[i] ? *(DWORD*)(a.at[i] + 8) : 0; if (a.at[i] && In(units, id)) n += Haste(id, on); }
    static int said; if (n && ++said <= 40) Log("howitzers: %d guns, %s aim\r\n", n, on ? "fast" : "normal");
}

// What the player sees of it: with Caps Lock on and one of his howitzers selected, a line at the mouse says what the next order does. Also while "fire position" waits for its place.
struct Barrel { DWORD name[2]; int aim, guided; }; static Barrel g_barrel[48]; static int g_barrels; static DWORD g_barrel_world;
static void Barrels(DWORD me) { // in every step, inside the lock
    g_barrels = 0; g_barrel_world = *(DWORD*)WORLD; const Arr w = Active(0x208), c = Active(COMPANY);
    for (DWORD i = 0; i < w.count && g_barrels < 48; ++i) {
        const DWORD m = w.at[i]; if (!m || *(DWORD*)m != 0x19bf3a8u) continue; const DWORD id = *(DWORD*)(m + 8), unit = id ? Unit(id) : 0; if (!unit || Player(unit) != me) continue; const DWORD* t = *(const DWORD**)(m + 0x20); int aim = 0; Shells o; const bool pair = ShellsOf(m, o); if (pair) aim = 1;
        else        for (DWORD k = 0, n = *(DWORD*)(m + 0x24); t && k < n && k < 16; ++k) for (DWORD j = 0, at = *(DWORD*)(t[k] + 0x20), e = *(DWORD*)(t[k] + 0x24); at && j < e && j < 16; ++j, at += 0x70) { DWORD d = *(DWORD*)(at + 0x14); for (const auto& q : Q_) if (!q.real) break; else if (q.copy == d) d = q.real; if (Tube(d)) aim = (int)(*(float*)(*(DWORD*)(d + 0xc) + 0x58) + 0.5f); }
        if (!aim) continue; const DWORD k = Of(c, id); g_barrel[g_barrels++] = {{Named2(id), k ? Named2(*(DWORD*)(k + 0x10)) : 0}, aim, pair ? o.left : -1};
    }
}
static void BarrelHint(DWORD label, DWORD to) { // interface thread, with the first name label of every picture
    static DWORD first, at; const DWORD t = GetTickCount(); if (label != first) { if (t - at < 120) return; first = label; } at = t;
    if (!HastyOn() || !g_view || g_view_world != *(DWORD*)WORLD) return; const Ids* l = Selected(g_view); if (!l || !l->at) return; int aim = 0, guided = -1;
    EnterCriticalSection(&g_cs); if (g_barrel_world == *(DWORD*)WORLD) for (int i = 0; i < g_barrels; ++i) for (DWORD k = 0; k < l->count && k < 64; ++k) if (l->at[k] && (l->at[k] == g_barrel[i].name[0] || l->at[k] == g_barrel[i].name[1]) && (g_barrel[i].aim > aim || g_barrel[i].guided >= 0)) { if (g_barrel[i].aim > aim) aim = g_barrel[i].aim; if (g_barrel[i].guided >= 0) guided = (guided < 0 ? 0 : guided) + g_barrel[i].guided; } LeaveCriticalSection(&g_cs); if (!aim) return;
    HWND w = GetForegroundWindow(); DWORD pid = 0; POINT p; RECT r; GetWindowThreadProcessId(w, &pid); if (pid != GetCurrentProcessId() || !GetCursorPos(&p) || !ScreenToClient(w, &p) || !GetClientRect(w, &r) || r.bottom < 300) return;
    char text[96]; const int quick = aim / 3 > (int)FAST_LEAST ? aim / 3 : (int)FAST_LEAST; const float metres = 1.75f / 130; if (guided >= 0) { if (!guided) lstrcpyA(text, "NO GUIDED SHELLS LEFT"); else wsprintfA(text, "GUIDED SHELLS: %d LEFT", guided); } else if (GetTickCount() - g_spread_at < 400) wsprintfA(text, "FAST AIM: %d S - SPREAD %d M, NOT %d M", quick, (int)(g_spread[0] * metres + 0.5f), (int)(g_spread[1] * metres + 0.5f)); else wsprintfA(text, "FAST AIM: %d S - SPREAD 1.3X", quick); const float dot = r.bottom / 720.0f < 1 ? 1 : r.bottom / 720.0f, wide = lstrlenA(text) * 6 * dot; float x = p.x - wide / 2, y = p.y + r.bottom * 0.085f;
    if (x < 4) x = 4; if (x + wide > r.right - 4) x = r.right - 4 - wide; if (y > r.bottom - 12 * dot) y = p.y - r.bottom * 0.05f; Words(to, x, y, dot, text, 0xffffa845); static bool said; if (!said) { said = true; Log("howitzers: hint at %d,%d\r\n", (int)x, (int)y); }
}
