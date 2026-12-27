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
