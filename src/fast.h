// Part of command.cpp: fast mode for old howitzers. With Caps Lock on, the orders of the player say so (bit in the mark that group speed uses, slot PACE), and every computer
// gives the howitzers in that order a hasty aim: a third of the time (10 seconds at least), but the shells land 1.3 times as far apart. The next order without it brings the normal aim back.
// Aim and spread are always read through the weapon: entry -> TMountedWeaponDescriptor (+0x14) -> TAmmunition (+0xc). A howitzer in fast mode points to a copy of the two; the mod's data stays as it is.
static const float FAST_LEAST = 10, FAST_SPREAD = 1.3f, OLD_AIM = 20; struct Hasty { DWORD real, copy; }; static Hasty Q_[64];
static bool Tube(DWORD d) { const DWORD m = d ? *(DWORD*)(d + 0xc) : 0; return m && *(DWORD*)(m + 0xec) == 1 && *(BYTE*)(m + 0xf1) && *(float*)(m + 0x54) == 200.0f && *(float*)(m + 0x58) >= OLD_AIM; } // a shell in an arc from a gun, not a rocket or a mortar, and slow to aim
static DWORD HastyOf(DWORD d) { // the copy for this weapon, made once
    for (auto& q : Q_) { if (q.real == d) return q.copy; if (q.real) continue;
        const DWORD at = (DWORD)VirtualAlloc(nullptr, 0x400, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!at) return 0; const DWORD m = *(DWORD*)(d + 0xc), m2 = at + 0x100; if (!Rd(d, (void*)at, 0x60) || !Rd(m, (void*)m2, 0x140)) return 0;
        *(DWORD*)(at + 4) = *(DWORD*)(m2 + 4) = 0x20000001; /* its count of users never reaches zero */ *(DWORD*)(at + 0xc) = m2; const float aim = *(float*)(m + 0x58) / 3; *(float*)(m2 + 0x58) = aim > FAST_LEAST ? aim : FAST_LEAST; *(float*)(m2 + 0x9c) *= FAST_SPREAD; *(float*)(m2 + 0xa0) *= FAST_SPREAD;
        q.copy = at; q.real = d; return at; }
    return 0;
}
static int Haste(DWORD id, bool on) { // the weapons of one unit
    const DWORD m = Both(0x208, id); if (!m || *(DWORD*)m != 0x19bf3a8u) return 0; const DWORD* t = *(const DWORD**)(m + 0x20); int n = 0;
    for (DWORD i = 0, c = *(DWORD*)(m + 0x24); t && i < c && i < 16; ++i) for (DWORD k = 0, at = *(DWORD*)(t[i] + 0x20), e = *(DWORD*)(t[i] + 0x24); at && k < e && k < 16; ++k, at += 0x70) {
        DWORD& d = *(DWORD*)(at + 0x14); if (!on) { for (const auto& q : Q_) if (q.real && q.copy == d) { d = q.real; ++n; break; } } else if (Tube(d)) if (const DWORD c2 = HastyOf(d)) { d = c2; ++n; }
    }
    return n;
}
static void Hastes(const List* units, bool on) { // every order for a place comes by here
    if (!units || !units->at || !units->count) return; if (!on && !Q_[0].real) return; int n = 0; const Arr a = Active(PLACE);
    for (DWORD i = 0; i < a.count; ++i) { const DWORD id = a.at[i] ? *(DWORD*)(a.at[i] + 8) : 0; if (a.at[i] && In(units, id)) n += Haste(id, on); }
    static int said; if (n && ++said <= 40) Log("howitzers: %d guns, %s aim\r\n", n, on ? "fast" : "normal");
}

// What the player sees of it: with Caps Lock on and one of his howitzers selected, a line at the mouse says what the next order does. Also while "fire position" waits for its place.
struct Barrel { DWORD name[2]; int aim; }; static Barrel g_barrel[48]; static int g_barrels; static DWORD g_barrel_world;
static void Barrels(DWORD me) { // in every step, inside the lock
    g_barrels = 0; g_barrel_world = *(DWORD*)WORLD; const Arr w = Active(0x208), c = Active(COMPANY);
    for (DWORD i = 0; i < w.count && g_barrels < 48; ++i) {
        const DWORD m = w.at[i]; if (!m || *(DWORD*)m != 0x19bf3a8u) continue; const DWORD id = *(DWORD*)(m + 8), unit = id ? Unit(id) : 0; if (!unit || Player(unit) != me) continue; const DWORD* t = *(const DWORD**)(m + 0x20); int aim = 0;
        for (DWORD k = 0, n = *(DWORD*)(m + 0x24); t && k < n && k < 16; ++k) for (DWORD j = 0, at = *(DWORD*)(t[k] + 0x20), e = *(DWORD*)(t[k] + 0x24); at && j < e && j < 16; ++j, at += 0x70) { DWORD d = *(DWORD*)(at + 0x14); for (const auto& q : Q_) if (q.real && q.copy == d) d = q.real; if (Tube(d)) aim = (int)(*(float*)(*(DWORD*)(d + 0xc) + 0x58) + 0.5f); }
        if (!aim) continue; const DWORD k = Of(c, id); g_barrel[g_barrels++] = {{Named2(id), k ? Named2(*(DWORD*)(k + 0x10)) : 0}, aim};
    }
}
static void BarrelHint(DWORD label, DWORD to) { // interface thread, with the first name label of every picture
    static DWORD first, at; const DWORD t = GetTickCount(); if (label != first) { if (t - at < 120) return; first = label; } at = t;
    if (!(GetKeyState(VK_CAPITAL) & 1) || !g_view || g_view_world != *(DWORD*)WORLD) return; const Ids* l = Selected(g_view); if (!l || !l->at) return; int aim = 0;
    EnterCriticalSection(&g_cs); if (g_barrel_world == *(DWORD*)WORLD) for (int i = 0; i < g_barrels; ++i) for (DWORD k = 0; k < l->count && k < 64; ++k) if (l->at[k] && (l->at[k] == g_barrel[i].name[0] || l->at[k] == g_barrel[i].name[1]) && g_barrel[i].aim > aim) aim = g_barrel[i].aim; LeaveCriticalSection(&g_cs); if (!aim) return;
    HWND w = GetForegroundWindow(); DWORD pid = 0; POINT p; RECT r; GetWindowThreadProcessId(w, &pid); if (pid != GetCurrentProcessId() || !GetCursorPos(&p) || !ScreenToClient(w, &p) || !GetClientRect(w, &r) || r.bottom < 300) return;
    char text[64]; const int quick = aim / 3 > (int)FAST_LEAST ? aim / 3 : (int)FAST_LEAST; wsprintfA(text, "FAST AIM: %d S - SPREAD 1.3X", quick); const float dot = r.bottom / 720.0f < 1 ? 1 : r.bottom / 720.0f, wide = lstrlenA(text) * 6 * dot; float x = p.x - wide / 2, y = p.y + r.bottom * 0.085f;
    if (x < 4) x = 4; if (x + wide > r.right - 4) x = r.right - 4 - wide; if (y > r.bottom - 12 * dot) y = p.y - r.bottom * 0.05f; Words(to, x, y, dot, text, 0xffffa845); static bool said; if (!said) { said = true; Log("howitzers: hint at %d,%d\r\n", (int)x, (int)y); }
}
