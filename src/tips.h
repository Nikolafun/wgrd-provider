// Rockets of the mod's own models disappear when they are fired and come back when the launcher is loaded again. Pictures only.
// In such a model the rockets hang on bones of their own, dkws_tip_01, dkws_tip_02 ... (up to 12), in the order in which they are fired. The simulation step tells the picture of the unit which
// part of the salvo is gone, as a value with a name, the way the game itself tells it the damage. The part of the picture that turns the turret then folds the bones up whose rockets are gone.
#pragma once
static const DWORD TURRET_VT = 0x1a24640u, TURRET_INIT = 0x1497b00u, TURRET_RUN = 0x148fa50u; static const int TIPS = 12;
static struct Tip { volatile DWORD op; int n, bone[TIPS]; } g_tip[256]; static volatile LONG g_tips; static DWORD g_tip_word[2]; static bool g_tips_on; static CRITICAL_SECTION g_tip_lock;
static void __fastcall TurretInit(DWORD op, void* edx, DWORD at) {
    ((void (__fastcall*)(DWORD, void*, DWORD))TURRET_INIT)(op, edx, at); const DWORD a = at ? *(DWORD*)at : 0, mesh = a ? *(DWORD*)(a + 8) : 0; if (!mesh) return;
    struct Locked { Locked() { EnterCriticalSection(&g_tip_lock); } ~Locked() { LeaveCriticalSection(&g_tip_lock); } } locked; static WORD name[TIPS]; static volatile LONG ready; if (!ready) { for (int k = 0; k < TIPS; ++k) { char s[16] = "dkws_tip_00"; s[9] = (char)('0' + (k + 1) / 10); s[10] = (char)('0' + (k + 1) % 10); DWORD w[2] = {}; ((void (__fastcall*)(DWORD*, void*, const char*))0x4e7a30u)(w, nullptr, s); name[k] = (WORD)w[0]; } ((void (__fastcall*)(DWORD*, void*, const char*))0x4e8800u)(g_tip_word, nullptr, "dkws_gone"); ready = 1; }
    int bone[TIPS], n = 0; while (n < TIPS) { const int i = ((int (__fastcall*)(DWORD, void*, DWORD))0x14701a0u)(mesh, nullptr, name[n]); if (i < 0) break; bone[n++] = i; }
    int free_ = -1; for (int i = 0; i < g_tips; ++i) { if (g_tip[i].op == op) { g_tip[i].op = 0; } if (!g_tip[i].op && free_ < 0) free_ = i; } if (!n) return; // this address belonged to another picture before
    if (free_ < 0) { if (g_tips >= 256) return; free_ = InterlockedIncrement(&g_tips) - 1; if (free_ >= 256) return; } g_tip[free_].n = n; memcpy(g_tip[free_].bone, bone, sizeof bone); g_tip[free_].op = op;
    static int said; if (++said <= 12) Log("rockets: a picture with %d of them\r\n", n);
}
static void __fastcall TurretRun(DWORD op, void* edx, DWORD pose, DWORD values, DWORD how) {
    ((void (__fastcall*)(DWORD, void*, DWORD, DWORD, DWORD))TURRET_RUN)(op, edx, pose, values, how); const int all = g_tips < 256 ? g_tips : 256; for (int i = 0; i < all; ++i) if (const Tip& t = g_tip[i]; t.op == op) {
        if (!((DWORD (__fastcall*)(DWORD, void*, const DWORD*))0x14841a0u)(values + 0x8c, nullptr, g_tip_word)) return; // nobody has told this picture yet: all rockets are there. The game's own question for the value crashes then (0.69.5)
        const float gone = ((float (__fastcall*)(DWORD, void*, DWORD, DWORD))0x14950e0u)(values, nullptr, g_tip_word[0], how) * t.n; static bool said; if (!said && gone > 0.5f) { said = true; Log("rockets: the first one is gone from a picture\r\n"); }
        if (gone > 0.5f) Mark(4); for (int k = 0; k < t.n && gone > k + 0.95f; ++k) { alignas(16) float m[12]; ((void (__fastcall*)(DWORD, void*, float*, DWORD))0x6a4790u)(pose, nullptr, m, t.bone[k]); for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) m[4 * r + c] *= 0.0001f; ((void (__fastcall*)(DWORD, void*, const float*, DWORD))0x6a5580u)(pose, nullptr, m, t.bone[k]); }
        return;
    }
}
static void Tips(int now) { // in every step; only tells, changes nothing in the simulation
    if (!g_tips_on || g_tips < 1) return; static struct { DWORD id; float gone; int at; } T_[4096]; static DWORD world; const DWORD w = *(DWORD*)WORLD; if (w != world) { world = w; memset(T_, 0, sizeof T_); }
    const Arr guns = Active(0x208); for (DWORD i = 0; i < guns.count && i < 4096; ++i) {
        const DWORD m = guns.at[i]; if (!m || *(DWORD*)m != 0x19bf3a8u) continue; const DWORD id = *(DWORD*)(m + 8), *t = *(const DWORD**)(m + 0x20); float gone = -1;
        for (DWORD e = 0, n = *(DWORD*)(m + 0x24); t && e < n && e < 4 && gone < 0; ++e) for (DWORD k = 0, at = *(DWORD*)(t[e] + 0x20), c = *(DWORD*)(t[e] + 0x24); at && k < c && k < 4; ++k, at += 0x70) {
            const DWORD d = *(DWORD*)(at + 0x14), ammo = d ? *(DWORD*)(d + 0xc) : 0; const Stock* s = (const Stock*)*(DWORD*)(at + 0x6c); if (!ammo || !s || !*(BYTE*)(ammo + 0xf1) || !s->salvo) continue; const int kind = *(int*)(ammo + 0xec);
            if (kind == 5 || (kind == 1 && *(float*)(ammo + 0x54) == 40.0f)) { gone = 1 - (float)s->magazine / (float)s->salvo; if (gone < 0) gone = 0; break; }
        }
        if (gone < 0) continue; auto& x = T_[i]; if (x.id != id + 1) { x.id = id + 1; x.gone = 0; x.at = now; } if (gone == x.gone && (gone == 0 || now - x.at < 25)) continue;
        DWORD key = id; const DWORD picture = ((DWORD (__cdecl*)(DWORD*))0xa72690u)(&key); if (!picture) continue; ((void (__fastcall*)(DWORD, void*, const DWORD*, const float*))0xa76a40u)(picture, nullptr, g_tip_word, &gone);
        static int said; if (gone != x.gone && ++said <= 60) Log("rockets: unit %08x, %d of 100 gone\r\n", id, (int)(gone * 100 + 0.5f)); x.gone = gone; x.at = now;
    }
}
static void TipsStart() {
    DWORD v[4] = {}; if (!Rd(TURRET_VT, v, sizeof v) || v[1] != TURRET_INIT || v[3] != TURRET_RUN) { Log("rockets that disappear off: unexpected game version\r\n"); return; }
    InitializeCriticalSection(&g_tip_lock); g_tips_on = Swap(TURRET_VT + 4, TURRET_INIT, (void*)&TurretInit, "rockets that disappear") && Swap(TURRET_VT + 12, TURRET_RUN, (void*)&TurretRun, "rockets that disappear, pictures");
}
